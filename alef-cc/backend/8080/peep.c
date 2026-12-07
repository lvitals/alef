#include <u.h>
#include <libc.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include "../backend.h"
#include "../../middle/ir.h"
#include "zsel.h"

/*
 * The Z80 family's peephole pass over the text of one function: it follows
 * what each 8-bit register and each frame byte (ix+d) holds - the same
 * value, a known constant, or unknown - and drops a load or store that
 * moves a value to where it already is.  The selector keeps no value in a
 * register between IR instructions, so a value it just stored is often
 * loaded back, or copied from HL to DE where DE already holds it.
 *
 * LD changes no flag, so dropping one never changes a branch.  Whatever is
 * not understood forgets everything: a label (another path joins), a call
 * (the callee, or a runtime helper reading bytes after its CALL), a store
 * through a pointer (it may point into the frame), an IX change, inline
 * assembly (between `.relax off` and `.relax on`).
 */

enum {
	RA, RB, RC, RD, RE, RH, RL, NREG,
	NCELL = 512,		/* (ix-256) .. (ix+255) */
	CONSTID = 1 << 20	/* the value id of constant byte k: CONSTID + k */
};

static int reg[NREG];
static int cell[NCELL];		/* 0: unknown */
static int nextid;

static int
freshid(void)
{
	return ++nextid;
}

uchar zsel_cellsafe[512];
char zsel_cellentry[512];

/* a store through a pointer, a call: the frame bytes of temporaries
 * (zsel_cellsafe) keep their values - nothing points at them */
static void
forgetmem(void)
{
	int c;

	for(c = 0; c < NCELL; c++)
		if(!zsel_cellsafe[c])
			cell[c] = 0;
}

/* IX moved: no frame byte is known */
static void
forgetframe(void)
{
	memset(cell, 0, sizeof cell);
}

static void
forget(void)
{
	int r;

	for(r = 0; r < NREG; r++)
		reg[r] = freshid();
	forgetframe();
}

/* the 8-bit register named s, or -1 */
static int
reg8(const char *s)
{
	if(s[0] == 0 || s[1] != 0)
		return -1;
	switch(s[0]) {
	case 'a': return RA;
	case 'b': return RB;
	case 'c': return RC;
	case 'd': return RD;
	case 'e': return RE;
	case 'h': return RH;
	case 'l': return RL;
	}
	return -1;
}

/* the pair named s: its high and low registers, or 0 */
static int
pair(const char *s, int *hi, int *lo)
{
	if(!strcmp(s, "bc")) { *hi = RB; *lo = RC; return 1; }
	if(!strcmp(s, "de")) { *hi = RD; *lo = RE; return 1; }
	if(!strcmp(s, "hl")) { *hi = RH; *lo = RL; return 1; }
	return 0;
}

/* (ix+d) or (ix-d): the cell index, or -1 */
static int
ixcell(const char *s)
{
	char *end;
	long d;

	if(strncmp(s, "(ix", 3) != 0 || (s[3] != '+' && s[3] != '-'))
		return -1;
	d = strtol(s + 3, &end, 10);
	if(end == s + 3 || strcmp(end, ")") != 0 || d < -256 || d > 255)
		return -1;
	return (int)d + 256;
}

/* a plain number (decimal or 0x): its value in v */
static int
number(const char *s, long *v)
{
	char *end;

	if(!isdigit((uchar)s[0]) && !(s[0] == '-' && isdigit((uchar)s[1])))
		return 0;
	*v = strtol(s, &end, 0);
	return *end == 0;
}

static int
constid(long v)
{
	return CONSTID + (int)(v & 255);
}

/* an operand that is memory but not a frame byte: (hl), (de), (bc),
 * (iy+d), (nn) */
static int
othermem(const char *s)
{
	return s[0] == '(' && ixcell(s) < 0;
}

/* the instruction writes memory through a pointer, or does not say where */
static void
memwrite(const char *dst)
{
	int c = ixcell(dst);

	if(c >= 0)
		cell[c] = 0;
	else if(!strcmp(dst, "(hl)") || !strcmp(dst, "(de)") || !strcmp(dst, "(bc)"))
		forgetmem();	/* a pointer: it may point into the frame */
}

/*
 * One instruction: its effect on the state; returns 1 when it moves a
 * value to where it already is (the caller drops it).
 */
static int
step(const char *mn, char ops[][64], int nops)
{
	int r, s, c, hi, lo, h2, l2, t;
	long v;
	const char *a = nops > 0 ? ops[0] : "", *b = nops > 1 ? ops[1] : "";

	if(!strcmp(mn, "ld") && nops == 2) {
		r = reg8(a);
		if(r >= 0) {
			if((s = reg8(b)) >= 0) {
				if(reg[r] == reg[s])
					return 1;
				reg[r] = reg[s];
			} else if((c = ixcell(b)) >= 0) {
				if(cell[c] != 0 && cell[c] == reg[r])
					return 1;
				if(cell[c] == 0)
					cell[c] = freshid();
				reg[r] = cell[c];
			} else if(number(b, &v)) {
				if(reg[r] == constid(v))
					return 1;
				reg[r] = constid(v);
			} else
				reg[r] = freshid();	/* (hl), (nn), i, r... */
			return 0;
		}
		if((c = ixcell(a)) >= 0) {
			if((s = reg8(b)) >= 0) {
				if(cell[c] == reg[s])
					return 1;
				cell[c] = reg[s];
			} else if(number(b, &v)) {
				if(cell[c] == constid(v))
					return 1;
				cell[c] = constid(v);
			} else
				cell[c] = 0;
			return 0;
		}
		if(pair(a, &hi, &lo)) {
			if(pair(b, &h2, &l2)) {
				/* not an instruction of the family: forget */
				reg[hi] = freshid();
				reg[lo] = freshid();
			} else if(number(b, &v)) {
				if(reg[hi] == constid(v >> 8) && reg[lo] == constid(v))
					return 1;
				reg[hi] = constid(v >> 8);
				reg[lo] = constid(v);
			} else {
				reg[hi] = freshid();
				reg[lo] = freshid();
			}
			return 0;
		}
		if(!strcmp(a, "ix") || !strcmp(a, "ixh") || !strcmp(a, "ixl")) {
			forgetframe();
			return 0;
		}
		if(!strcmp(a, "sp") || !strcmp(a, "iy") || !strcmp(a, "iyh") || !strcmp(a, "iyl") ||
		   !strcmp(a, "i") || !strcmp(a, "r"))
			return 0;
		if(othermem(a)) {
			memwrite(a);
			return 0;
		}
		forget();
		return 0;
	}
	if(!strcmp(mn, "ex") && nops == 2 && !strcmp(a, "de") && !strcmp(b, "hl")) {
		t = reg[RD]; reg[RD] = reg[RH]; reg[RH] = t;
		t = reg[RE]; reg[RE] = reg[RL]; reg[RL] = t;
		return 0;
	}
	if(!strcmp(mn, "push") || !strcmp(mn, "out") || !strcmp(mn, "cp") ||
	   !strcmp(mn, "bit") || !strcmp(mn, "di") || !strcmp(mn, "ei") ||
	   !strcmp(mn, "nop") || !strcmp(mn, "scf") || !strcmp(mn, "ccf") ||
	   !strcmp(mn, "halt"))
		return 0;
	if(!strcmp(mn, "pop")) {
		if(pair(a, &hi, &lo)) {
			reg[hi] = freshid();
			reg[lo] = freshid();
		} else if(!strcmp(a, "af"))
			reg[RA] = freshid();
		else if(!strcmp(a, "ix"))
			forgetframe();
		return 0;
	}
	/* jumps: a conditional one falls through with the state; after an
	 * unconditional one only a label leads on */
	if(!strcmp(mn, "jp") || !strcmp(mn, "jr") || !strcmp(mn, "ret") ||
	   !strcmp(mn, "reti") || !strcmp(mn, "retn") || !strncmp(mn, "jp", 2))
		return 0;
	if(!strcmp(mn, "djnz")) {
		reg[RB] = freshid();
		return 0;
	}
	/* 8-bit arithmetic: A, or the register or byte operated on */
	if(!strcmp(mn, "add") || !strcmp(mn, "adc") || !strcmp(mn, "sub") ||
	   !strcmp(mn, "sbc") || !strcmp(mn, "and") || !strcmp(mn, "or") ||
	   !strcmp(mn, "xor")) {
		if(nops == 2 && pair(a, &hi, &lo)) {
			reg[hi] = freshid();
			reg[lo] = freshid();
		} else if(nops == 2 && (!strcmp(a, "ix") || !strcmp(a, "iy"))) {
			if(a[1] == 'x')
				forgetframe();
		} else
			reg[RA] = freshid();
		return 0;
	}
	if(!strcmp(mn, "inc") || !strcmp(mn, "dec") || !strcmp(mn, "rl") ||
	   !strcmp(mn, "rr") || !strcmp(mn, "rlc") || !strcmp(mn, "rrc") ||
	   !strcmp(mn, "sla") || !strcmp(mn, "sra") || !strcmp(mn, "srl") ||
	   !strcmp(mn, "sll") || !strcmp(mn, "set") || !strcmp(mn, "res")) {
		const char *o = nops == 2 ? b : a;

		if((r = reg8(o)) >= 0)
			reg[r] = freshid();
		else if(pair(o, &hi, &lo)) {
			reg[hi] = freshid();
			reg[lo] = freshid();
		} else if(!strcmp(o, "ix") || !strcmp(o, "ixh") || !strcmp(o, "ixl"))
			forgetframe();
		else if(o[0] == '(')
			memwrite(o);
		return 0;
	}
	if(!strcmp(mn, "neg") || !strcmp(mn, "cpl") || !strcmp(mn, "daa") ||
	   !strcmp(mn, "rla") || !strcmp(mn, "rra") || !strcmp(mn, "rlca") ||
	   !strcmp(mn, "rrca")) {
		reg[RA] = freshid();
		return 0;
	}
	if(!strcmp(mn, "in")) {
		if((r = reg8(a)) >= 0)
			reg[r] = freshid();
		else
			forget();
		return 0;
	}
	/* a call: the registers lost, the temporaries' frame bytes kept (a
	 * runtime helper may move frame bytes: everything lost) */
	if(!strcmp(mn, "call") && nops == 1 && strncmp(a, "__z80_", 6) != 0) {
		for(r = 0; r < NREG; r++)
			reg[r] = freshid();
		forgetmem();
		return 0;
	}
	/* block moves, everything else */
	forget();
	return 0;
}

/* the mnemonic and operands of an instruction line "\tmn a,b" */
static int
parse(const char *line, long n, char *mn, char ops[][64], int *nops)
{
	long i = 0, k;
	int depth;

	if(n < 2 || line[0] != '\t' || !isalpha((uchar)line[1]))
		return 0;
	i = 1;
	for(k = 0; i < n && isalnum((uchar)line[i]) && k < 15; i++)
		mn[k++] = line[i];
	mn[k] = 0;
	*nops = 0;
	while(i < n && line[i] == ' ')
		i++;
	while(i < n && *nops < 3) {
		depth = 0;
		for(k = 0; i < n && (line[i] != ',' || depth > 0) && k < 63; i++) {
			if(line[i] == '(')
				depth++;
			else if(line[i] == ')')
				depth--;
			if(line[i] != ' ')
				ops[*nops][k++] = line[i];
		}
		ops[*nops][k] = 0;
		(*nops)++;
		if(i < n && line[i] == ',')
			i++;
	}
	return 1;
}


/*-- Control flow: jumps to jumps, jumps over jumps, dead code ---------------*/

typedef struct {
	char *s;	/* the line, without its newline */
	int dead;
	int entrymove;	/* a register parameter moved to its home (homes) */
	long loc;	/* -g: the source line from this line on (0: the same) */
} Line;

static Line *lines;
static int nlines;

/*
 * Text[0..len) into lines[]. A "\t.loc n" line (-g, select.c) is not one
 * of them: n goes with the line after it, so that no pass sees it and
 * the code is the same with and without it.
 */
static void
loadlines(char *text, long len)
{
	long i, e, loc;
	int cap;

	nlines = 0;
	cap = 256;
	lines = malloc(cap * sizeof *lines);
	loc = 0;
	for(i = 0; i < len; i = e + 1) {
		for(e = i; e < len && text[e] != '\n'; e++)
			;
		if(e - i > 6 && strncmp(text + i, "\t.loc ", 6) == 0) {
			loc = strtol(text + i + 6, nil, 10);
			continue;
		}
		if(nlines == cap)
			lines = realloc(lines, (cap *= 2) * sizeof *lines);
		lines[nlines].s = malloc(e - i + 1);
		memcpy(lines[nlines].s, text + i, e - i);
		lines[nlines].s[e - i] = 0;
		lines[nlines].dead = 0;
		lines[nlines].entrymove = 0;
		lines[nlines].loc = loc;
		loc = 0;
		nlines++;
	}
}

/* The live lines back into text, each source line before the first live
 * line from it on (a dead line's to the next one); returns the length. */
static long
storelines(char *text)
{
	long out, loc;
	int k;

	out = 0;
	loc = 0;
	for(k = 0; k < nlines; k++) {
		if(lines[k].loc != 0)
			loc = lines[k].loc;
		if(!lines[k].dead) {
			size_t l = strlen(lines[k].s);

			if(loc != 0)
				out += sprintf(text + out, "\t.loc %ld\n", loc);
			loc = 0;
			memcpy(text + out, lines[k].s, l);
			out += (long)l;
			text[out++] = '\n';
		}
		free(lines[k].s);
	}
	free(lines);
	return out;
}

/* "\t<jp|jr><cc> __z80_L<n>": the condition in cc ("" when none) and the
 * label's number, or -1 */
static long
jumpto(const char *s, char *cc)
{
	const char *p;
	int k;

	if(s[0] != '\t' || s[1] != 'j' || (s[2] != 'p' && s[2] != 'r'))
		return -1;
	for(p = s + 3, k = 0; isalpha((uchar)*p) && k < 3; p++)
		cc[k++] = *p;
	cc[k] = 0;
	if(strncmp(p, " __z80_L", 8) != 0)
		return -1;
	return strtol(p + 8, nil, 10);
}

/* "__z80_L<n>:": n, or -1 */
static long
labelof(const char *s)
{
	char *end;
	long n;

	if(strncmp(s, "__z80_L", 7) != 0)
		return -1;
	n = strtol(s + 7, &end, 10);
	return strcmp(end, ":") == 0 ? n : -1;
}

static const char *
invert(const char *cc)
{
	static const char *const pairs[][2] = {
		{ "z", "nz" }, { "nz", "z" }, { "c", "nc" }, { "nc", "c" },
		{ "p", "m" }, { "m", "p" }, { "pe", "po" }, { "po", "pe" },
	};
	int k;

	for(k = 0; k < 8; k++)
		if(!strcmp(cc, pairs[k][0]))
			return pairs[k][1];
	return nil;
}

/* the next live line after i, or nlines */
static int
nextlive(int i)
{
	for(i++; i < nlines && lines[i].dead; i++)
		;
	return i;
}

/* the line of label n, or -1 */
static int
findlabel(long n)
{
	int i;

	for(i = 0; i < nlines; i++)
		if(!lines[i].dead && labelof(lines[i].s) == n)
			return i;
	return -1;
}

/* the label a jump to label n ends at, following jumps */
static long
finaltarget(long n)
{
	int i, hops;
	long m;
	char cc[4];

	for(hops = 0; hops < 16; hops++) {
		i = findlabel(n);
		if(i < 0)
			return n;
		for(i = nextlive(i); i < nlines && labelof(lines[i].s) >= 0; i = nextlive(i))
			;
		if(i >= nlines || (m = jumpto(lines[i].s, cc)) < 0 || cc[0] != 0 || m == n)
			return n;
		n = m;
	}
	return n;
}

static int
referenced(long n)
{
	char name[32];
	size_t len;
	int i;
	const char *p;

	len = (size_t)snprintf(name, sizeof name, "__z80_L%ld", n);
	for(i = 0; i < nlines; i++) {
		if(lines[i].dead || labelof(lines[i].s) == n)
			continue;
		for(p = strstr(lines[i].s, name); p != nil; p = strstr(p + 1, name))
			if(!isdigit((uchar)p[len]))
				return 1;
	}
	return 0;
}

static void
setjump(int i, const char *cc, long n)
{
	char buf[48];

	snprintf(buf, sizeof buf, "\tjp%s __z80_L%ld", cc, n);
	free(lines[i].s);
	lines[i].s = strdup(buf);
}

static int
flowpass(void)
{
	int i, j, k, changed = 0, opaque = 0;
	long n, m, t;
	char cc[4], cc2[4];
	const char *inv;

	for(i = 0; i < nlines; i++) {
		if(lines[i].dead)
			continue;
		if(!strncmp(lines[i].s, "\t.relax off", 11))
			opaque = 1;
		else if(!strncmp(lines[i].s, "\t.relax on", 10))
			opaque = 0;
		if(opaque)
			continue;
		if((n = jumpto(lines[i].s, cc)) >= 0) {
			/* to the place a jump there goes */
			if((t = finaltarget(n)) != n) {
				setjump(i, cc, t);
				n = t;
				changed = 1;
			}
			/* to the very next line */
			for(j = nextlive(i); j < nlines && labelof(lines[j].s) >= 0; j = nextlive(j))
				if(labelof(lines[j].s) == n) {
					lines[i].dead = 1;
					changed = 1;
					break;
				}
			if(lines[i].dead)
				continue;
			/* jpCC a; jp b; a: -> jp!CC b; a: */
			j = nextlive(i);
			k = j < nlines ? nextlive(j) : nlines;
			if(cc[0] && j < nlines && k < nlines && (m = jumpto(lines[j].s, cc2)) >= 0 &&
			   cc2[0] == 0 && labelof(lines[k].s) == n && (inv = invert(cc)) != nil) {
				setjump(i, inv, m);
				lines[j].dead = 1;
				changed = 1;
			}
		}
		/* nothing after a jump or a return runs before a label */
		if((jumpto(lines[i].s, cc) >= 0 && cc[0] == 0) || !strcmp(lines[i].s, "\tret")) {
			for(j = nextlive(i); j < nlines && lines[j].s[0] == '\t' && lines[j].s[1] != '.'; j = nextlive(j)) {
				lines[j].dead = 1;
				changed = 1;
			}
		}
	}
	/* labels nothing refers to */
	for(i = 0; i < nlines; i++)
		if(!lines[i].dead && (n = labelof(lines[i].s)) >= 0 && !referenced(n)) {
			lines[i].dead = 1;
			changed = 1;
		}
	return changed;
}

static long
zflow(char *text, long len)
{
	loadlines(text, len);
	while(flowpass())
		;
	return storelines(text);
}

/*-- Patterns: shorter sequences where the registers they leave are dead ------*/

enum {
	MA = 1, MB = 2, MC = 4, MD = 8, ME = 16, MH = 32, ML = 64, MF = 128,
	MALL = 255,
	KNEXT = 0, KJUMP, KCJUMP, KRET, KSTOP
};

/* the registers an operand names or addresses through */
static int
opregs(const char *s)
{
	int hi, lo, r;
	static const int bit[NREG] = { MA, MB, MC, MD, ME, MH, ML };

	if((r = reg8(s)) >= 0)
		return bit[r];
	if(pair(s, &hi, &lo))
		return bit[hi] | bit[lo];
	if(!strcmp(s, "(hl)"))
		return MH | ML;
	if(!strcmp(s, "(de)"))
		return MD | ME;
	if(!strcmp(s, "(bc)"))
		return MB | MC;
	if(!strcmp(s, "af"))
		return MA | MF;
	return 0;
}

/* a register or pair written as a destination (not memory) */
static int
dstregs(const char *s)
{
	return s[0] == '(' ? 0 : opregs(s);
}

/* what line s reads and writes; the kind of control it passes on, and a
 * jump's label number (-1: not a __z80_L label) */
static int
effect(const char *s, int *rd, int *wr, long *target)
{
	char mn[16], ops[3][64], cc[4];
	int nops;
	const char *a, *b;

	*rd = *wr = 0;
	*target = -1;
	if(s[0] != '\t')
		return labelof(s) >= 0 || (s[0] && s[strlen(s) - 1] == ':') ? KNEXT : KSTOP;
	if(!strcmp(s, "\t.zcall bc")) {
		*rd = MB | MC;	/* becomes push bc */
		return KNEXT;
	}
	if(!strcmp(s, "\t.zcallend bc")) {
		*wr = MB | MC;	/* becomes pop bc */
		return KNEXT;
	}
	if(!strncmp(s, "\t.zcallreg ", 11)) {
		/* the registers the call that follows takes arguments in */
		*rd = (strstr(s + 11, "de") ? MD | ME : 0) | (strstr(s + 11, "bc") ? MB | MC : 0) |
			(strstr(s + 11, "hl") ? MH | ML : 0);
		return KNEXT;
	}
	if(!strncmp(s, "\t.loc", 5) || !strncmp(s, "\t.zcall", 7) || !strncmp(s, "\t.byte", 6))
		return KNEXT;	/* .byte: a frame helper's operand, after its call */
	if(!parse(s, (long)strlen(s), mn, ops, &nops))
		return KSTOP;
	a = nops > 0 ? ops[0] : "";
	b = nops > 1 ? ops[1] : "";
	if(!strncmp(mn, "jp", 2) || !strncmp(mn, "jr", 2)) {
		if(!strcmp(a, "(hl)") || !strcmp(a, "(ix)"))
			return KSTOP;
		*target = jumpto(s, cc);
		if(*target < 0)
			return KSTOP;	/* elsewhere: a tail call */
		if(cc[0]) {
			*rd = MF;
			return KCJUMP;
		}
		return KJUMP;
	}
	if(!strcmp(mn, "ret")) {
		*rd = MH | ML | (nops ? MF : 0);
		return nops ? KCJUMP : KRET;
	}
	if(!strcmp(mn, "call")) {
		if(nops != 1)
			return KSTOP;
		/* a runtime helper: its arguments in A, DE, HL or memory,
		 * never in B or C */
		if(!strncmp(a, "__z80_", 6))
			*rd = MA | MD | ME | MH | ML | MF;
		*wr = MALL;
		return KNEXT;
	}
	if(!strcmp(mn, "ld") && nops == 2) {
		*rd = (a[0] == '(' ? opregs(a) : 0) | opregs(b);
		*wr = dstregs(a);
		if(!strcmp(a, "sp"))
			*rd = opregs(b);
		return KNEXT;
	}
	if(!strcmp(mn, "lda")) {
		/* lda nn: A from memory; the Z280's lda rr,(x): an address */
		*wr = nops == 2 ? dstregs(a) : MA;
		*rd = nops == 2 ? opregs(b) : 0;
		return KNEXT;
	}
	if(!strcmp(mn, "sta")) {
		*rd = MA;
		return KNEXT;
	}
	if(!strcmp(mn, "ex") && !strcmp(a, "de") && !strcmp(b, "hl"))
		return KNEXT;	/* the caller swaps */
	if(!strcmp(mn, "push")) {
		*rd = opregs(a);
		return KNEXT;
	}
	if(!strcmp(mn, "pop")) {
		*wr = opregs(a);
		return KNEXT;
	}
	if(!strcmp(mn, "add") || !strcmp(mn, "adc") || !strcmp(mn, "sub") ||
	   !strcmp(mn, "sbc") || !strcmp(mn, "and") || !strcmp(mn, "or") ||
	   !strcmp(mn, "xor") || !strcmp(mn, "cp")) {
		int carry = !strcmp(mn, "adc") || !strcmp(mn, "sbc") ? MF : 0;

		if(nops == 2 && (!strcmp(a, "ix") || !strcmp(a, "iy"))) {
			*rd = opregs(b);
			*wr = MF;
		} else if(nops == 2 && opregs(a) && opregs(a) != MA) {	/* add hl,rr */
			*rd = opregs(a) | opregs(b) | carry;
			*wr = opregs(a) | MF;
		} else {
			const char *o = nops == 2 ? b : a;

			*rd = MA | opregs(o) | carry;
			*wr = MF | (strcmp(mn, "cp") ? MA : 0);
		}
		return KNEXT;
	}
	if(!strcmp(mn, "inc") || !strcmp(mn, "dec")) {
		*rd = opregs(a);
		*wr = dstregs(a) | ((dstregs(a) & (dstregs(a) - 1)) ? 0 : MF);
		if(!strcmp(a, "ix") || !strcmp(a, "iy") || !strcmp(a, "sp"))
			*wr = 0;
		return KNEXT;
	}
	if(!strcmp(mn, "rl") || !strcmp(mn, "rr") || !strcmp(mn, "rlc") ||
	   !strcmp(mn, "rrc") || !strcmp(mn, "sla") || !strcmp(mn, "sra") ||
	   !strcmp(mn, "srl") || !strcmp(mn, "sll")) {
		*rd = opregs(a) | (!strcmp(mn, "rl") || !strcmp(mn, "rr") ? MF : 0);
		*wr = dstregs(a) | MF;
		return KNEXT;
	}
	if(!strcmp(mn, "rla") || !strcmp(mn, "rra") || !strcmp(mn, "rlca") ||
	   !strcmp(mn, "rrca") || !strcmp(mn, "cpl") || !strcmp(mn, "neg") ||
	   !strcmp(mn, "daa")) {
		*rd = MA | MF;
		*wr = MA | MF;
		return KNEXT;
	}
	if(!strcmp(mn, "djnz")) {
		*target = jumpto(s, cc);
		*rd = MB;
		*wr = MB;
		return *target >= 0 ? KCJUMP : KSTOP;
	}
	if(!strcmp(mn, "out")) {
		*rd = opregs(b) | (!strcmp(a, "(c)") ? MB | MC : 0);
		return KNEXT;
	}
	if(!strcmp(mn, "in")) {
		*rd = !strcmp(b, "(c)") ? MB | MC : 0;
		*wr = dstregs(a) | (!strcmp(b, "(c)") ? MF : 0);
		return KNEXT;
	}
	if(!strcmp(mn, "di") || !strcmp(mn, "ei") || !strcmp(mn, "nop"))
		return KNEXT;
	if(!strcmp(mn, "scf") || !strcmp(mn, "ccf")) {
		*rd = MF;
		*wr = MF;
		return KNEXT;
	}
	return KSTOP;
}

/*
 * A walk over the paths from a line (deadfrom, celldeadfrom) follows each
 * jump; a loop brings it back to a target it is already following.  What
 * was asked there is being answered - a path that reads the value is found
 * by the walk that got there first - so the second arrival finds nothing
 * new.  walkmask[t]: the registers asked about at target t in this walk.
 */
enum { MaxWalk = 16 };
static int *walkid, *walkmask, walkcap, curwalk;

static void
newwalk(void)
{
	if(walkcap < nlines + 1) {
		walkcap = nlines + 64;
		walkid = realloc(walkid, walkcap * sizeof *walkid);
		walkmask = realloc(walkmask, walkcap * sizeof *walkmask);
		if(walkid == nil || walkmask == nil)
			abort();
		memset(walkid, 0, walkcap * sizeof *walkid);
	}
	curwalk++;
}

/* the walk reaches target line i asking about mask: 1 when it already did */
static int
walked(int i, int mask)
{
	if(i < 0 || i >= walkcap)
		return 0;
	if(walkid[i] != curwalk) {
		walkid[i] = curwalk;
		walkmask[i] = 0;
	}
	if((walkmask[i] & mask) == mask)
		return 1;
	walkmask[i] |= mask;
	return 0;
}

/* the registers in mask none of the paths from line i reads before writing
 * them: 1 when all are dead */
static int
deadfrom(int i, int mask, int depth)
{
	int rd, wr, k, steps, t;
	long target;

	if(depth == 0)
		newwalk();
	else if(walked(i, mask))
		return 1;
	for(steps = 0; i < nlines && steps < 400; steps++) {
		if(lines[i].dead) {
			i++;
			continue;
		}
		k = effect(lines[i].s, &rd, &wr, &target);
		if(k == KSTOP || (rd & mask))
			return 0;
		if(!strcmp(lines[i].s, "\tex de,hl")) {
			t = mask;
			mask &= ~(MD | ME | MH | ML);
			mask |= (t & MD ? MH : 0) | (t & ME ? ML : 0) | (t & MH ? MD : 0) | (t & ML ? ME : 0);
		}
		if(k == KRET)
			return 1;	/* only HL leaves, and rd had it */
		if(k == KCJUMP && target >= 0) {
			if(depth >= MaxWalk || (t = findlabel(target)) < 0 || !deadfrom(t, mask, depth + 1))
				return 0;
		}
		mask &= ~wr;
		if(mask == 0)
			return 1;
		if(k == KJUMP) {
			if(depth >= MaxWalk || (t = findlabel(target)) < 0)
				return 0;
			return deadfrom(t, mask, depth + 1);
		}
		i++;
	}
	return 0;
}

static int
isdead(int i, int mask)
{
	return deadfrom(i, mask, 0);
}

/* the frame byte c (an index of cell[]) as an operand: "(ix+d)" */
static void
cellname(int c, char *buf, size_t n)
{
	snprintf(buf, n, "(ix%+d)", c - 256);
}

/* no path from line i reads frame byte c before writing it, or returns */
static int
celldeadfrom(int i, int c, int depth)
{
	char name[16], mn[16], ops[3][64];
	int rd, wr, k, steps, t, nops, j, w;
	long target;

	if(depth == 0)
		newwalk();
	else if(walked(i, 1))
		return 1;
	cellname(c, name, sizeof name);
	for(steps = 0; i < nlines && steps < 400; steps++) {
		if(lines[i].dead) {
			i++;
			continue;
		}
		k = effect(lines[i].s, &rd, &wr, &target);
		if(k == KSTOP || !strncmp(lines[i].s, "\tcall __z80_", 12) ||
		   !strncmp(lines[i].s, "\t.byte", 6))
			return 0;	/* a frame helper may read it */
		if(parse(lines[i].s, (long)strlen(lines[i].s), mn, ops, &nops)) {
			/* written: ld (ix+d),r8 or ld (ix+d),n */
			if(!strcmp(mn, "ld") && nops == 2 && ixcell(ops[0]) == c &&
			   (reg8(ops[1]) >= 0 || isdigit((uchar)ops[1][0]) || ops[1][0] == '-'))
				return 1;
			/* read, or a word there or just below */
			for(j = 0; j < nops; j++)
				if((w = ixcell(ops[j])) == c || (w == c - 1 && w >= 0 &&
				    (pair(ops[1 - j], &t, &t) || !strcmp(ops[1 - j], "ix") ||
				     !strcmp(ops[1 - j], "iy"))))
					return 0;
		}
		if(k == KRET)
			return 1;
		if(k == KCJUMP && target >= 0)
			if(depth >= MaxWalk || (t = findlabel(target)) < 0 || !celldeadfrom(t, c, depth + 1))
				return 0;
		if(k == KJUMP) {
			if(depth >= MaxWalk || (t = findlabel(target)) < 0)
				return 0;
			return celldeadfrom(t, c, depth + 1);
		}
		i++;
	}
	return 0;
}

static void
setline(int i, const char *s)
{
	free(lines[i].s);
	lines[i].s = strdup((char*)s);
}

/* the next n instruction lines after i, no label between: 1 when there */
static int
seq(int i, int *at, int n)
{
	int k;

	at[0] = i;
	for(k = 1; k < n; k++) {
		at[k] = nextlive(at[k - 1]);
		while(at[k] < nlines && !strncmp(lines[at[k]].s, "\t.zcall", 7))
			at[k] = nextlive(at[k]);
		if(at[k] >= nlines || lines[at[k]].s[0] != '\t' || lines[at[k]].s[1] == '.')
			return 0;
	}
	return 1;
}

static int
is(int i, const char *s)
{
	return !strcmp(lines[i].s, s);
}

static long plabel = 1000000000;	/* labels of its own, past the selector's */

static int hholds(int i, const char *r);
static void insertline(int i, const char *text);
static int aside(int i, int mask);

static int
patternpass(void)
{
	int i, at[6], changed = 0, opaque = 0, c1, c2;
	char buf[96], x[64], y[64];

	for(i = 0; i < nlines; i++) {
		const char *s = lines[i].s;

		if(lines[i].dead)
			continue;
		if(!strncmp(s, "\t.relax off", 11))
			opaque = 1;
		else if(!strncmp(s, "\t.relax on", 10))
			opaque = 0;
		if(opaque || s[0] != '\t' || s[1] == '.')
			continue;
		/* a load into a register nothing reads again */
		if(!strncmp(s, "\tld ", 4) || !strncmp(s, "\tlda ", 5)) {
			char mn2[16], o2[3][64];
			int n2, rm = 0, hi, lo;

			if(parse(s, (long)strlen(s), mn2, o2, &n2) && n2 == 2 && !strcmp(mn2, "ld") &&
			   strcmp(o2[1], "(c)") != 0 && strcmp(o2[1], "i") != 0 && strcmp(o2[1], "r") != 0) {
				/* (ld a,i and ld a,r set the flags too) */
				static const int bit[NREG] = { MA, MB, MC, MD, ME, MH, ML };
				int r = reg8(o2[0]);

				if(r >= 0)
					rm = bit[r];
				else if(pair(o2[0], &hi, &lo))
					rm = bit[hi] | bit[lo];
			} else if(!strncmp(s, "\tlda ", 5) && strchr(s, ',') == nil)
				rm = MA;	/* lda nn (the Z280's lda rr,(x) is an address) */
			if(rm != 0 && isdead(nextlive(i), rm)) {
				lines[i].dead = 1;
				changed = 1;
				continue;
			}
		}
		/* add a,1 / sub 1 with the flags dead after: inc a / dec a */
		if((is(i, "\tadd a,1") || is(i, "\tsub 1")) && isdead(nextlive(i), MF)) {
			setline(i, s[1] == 'a' ? "\tinc a" : "\tdec a");
			changed = 1;
			continue;
		}
		/* ld l,X / dec hl / ld X,l, X a register or a frame byte, stepped
		 * through HL: dec X (inc X).  With ld a,l / or a / jp z|nz after
		 * it, the step's own Z serves the jump. */
		if(seq(i, at, 3) && !strncmp(s, "\tld l,", 6) &&
		   (is(at[1], "\tdec hl") || is(at[1], "\tinc hl")) &&
		   ((strlen(s + 6) == 1 && strchr("bcde", s[6]) != nil) || ixcell(s + 6) >= 0) &&
		   snprintf(buf, sizeof buf, "\tld %s,l", s + 6) > 0 && is(at[2], buf)) {
			int at6[6], t, ok = 0, n = 3;
			char cc[4];
			long target;

			snprintf(x, sizeof x, "%s", s + 6);
			if(seq(i, at6, 6) && is(at6[3], "\tld a,l") && is(at6[4], "\tor a") &&
			   (!strncmp(lines[at6[5]].s, "\tjpz ", 5) || !strncmp(lines[at6[5]].s, "\tjpnz ", 6)) &&
			   (target = jumpto(lines[at6[5]].s, cc)) >= 0 && (t = findlabel(target)) >= 0 &&
			   isdead(nextlive(at6[5]), MA | MH | ML | MF) && isdead(t, MA | MH | ML | MF)) {
				ok = 1;
				n = 5;
				memcpy(at, at6, sizeof at6);
			} else if(isdead(nextlive(at[2]), MH | ML | MF))
				ok = 1;
			if(ok) {
				snprintf(buf, sizeof buf, "\t%s %s", is(at[1], "\tdec hl") ? "dec" : "inc", x);
				setline(at[0], buf);
				for(t = 1; t < n; t++)
					lines[at[t]].dead = 1;
				changed = 1;
				continue;
			}
		}
		/* a word kept in BC or DE, used through HL: the pair itself -
		 * its step (inc/dec), a byte read or written through it */
		{
			static const char *pr[2][3] = { { "c", "b", "bc" }, { "e", "d", "de" } };
			int k, done = 0;

			for(k = 0; k < 2 && !done; k++) {
				char l1[16], l2[16], s1[16], s2[16], r;
				const char *lo = pr[k][0], *hi = pr[k][1], *rr = pr[k][2], *t;

				snprintf(l1, sizeof l1, "\tld l,%s", lo);
				snprintf(l2, sizeof l2, "\tld h,%s", hi);
				snprintf(s1, sizeof s1, "\tld %s,l", lo);
				snprintf(s2, sizeof s2, "\tld %s,h", hi);
				if(!is(i, l1))
					continue;
				if(seq(i, at, 5) && is(at[1], l2) && (is(at[2], "\tinc hl") || is(at[2], "\tdec hl")) &&
				   is(at[3], s1) && is(at[4], s2) && isdead(nextlive(at[4]), MH | ML)) {
					snprintf(buf, sizeof buf, "\t%.3s %s", lines[at[2]].s + 1, rr);
					setline(at[0], buf);
					lines[at[1]].dead = lines[at[2]].dead = lines[at[3]].dead = lines[at[4]].dead = 1;
					done = 1;
				} else if(seq(i, at, 4) && (is(at[1], "\tinc hl") || is(at[1], "\tdec hl")) &&
				   is(at[2], s1) && is(at[3], s2) && hholds(at[0], hi) &&
				   isdead(nextlive(at[3]), MH | ML)) {
					snprintf(buf, sizeof buf, "\t%.3s %s", lines[at[1]].s + 1, rr);
					setline(at[0], buf);
					lines[at[1]].dead = lines[at[2]].dead = lines[at[3]].dead = 1;
					done = 1;
				} else if(seq(i, at, 3) && is(at[1], l2) && is(at[2], "\tld a,(hl)") &&
				   isdead(nextlive(at[2]), MH | ML)) {
					snprintf(buf, sizeof buf, "\tld a,(%s)", rr);
					setline(at[0], buf);
					lines[at[1]].dead = lines[at[2]].dead = 1;
					done = 1;
				} else if(seq(i, at, 3) && is(at[1], l2) && !strncmp(t = lines[at[2]].s, "\tld ", 4) &&
				   strlen(t) == 10 && !strcmp(t + 5, ",(hl)") && strchr("bcdel", r = t[4]) != nil &&
				   r != lo[0] && r != hi[0] &&
				   isdead(nextlive(at[2]), MA | MH | (r == 'l' ? 0 : ML))) {
					snprintf(buf, sizeof buf, "\tld a,(%s)", rr);
					setline(at[0], buf);
					snprintf(buf, sizeof buf, "\tld %c,a", r);
					setline(at[1], buf);
					lines[at[2]].dead = 1;
					done = 1;
				} else if(seq(i, at, 3) && is(at[1], l2) && !strncmp(t = lines[at[2]].s, "\tld (hl),", 9) &&
				   strlen(t) == 10 && strchr("abcde", r = t[9]) != nil &&
				   isdead(nextlive(at[2]), MH | ML | (r == 'a' ? 0 : MA))) {
					if(r == 'a') {
						snprintf(buf, sizeof buf, "\tld (%s),a", rr);
						setline(at[0], buf);
						lines[at[1]].dead = 1;
					} else {
						snprintf(buf, sizeof buf, "\tld a,%c", r);
						setline(at[0], buf);
						snprintf(buf, sizeof buf, "\tld (%s),a", rr);
						setline(at[1], buf);
					}
					lines[at[2]].dead = 1;
					done = 1;
				}
			}
			if(done) {
				changed = 1;
				continue;
			}
		}
		/* ld e,R / add a,e (adc, sbc, sub, and, or, xor, cp) with E dead
		 * after: the operation on R itself */
		if(seq(i, at, 2) && !strncmp(s, "\tld e,", 6) && strlen(s) == 7 &&
		   strchr("bcdhl", s[6]) != nil && isdead(nextlive(at[1]), ME)) {
			static const char *opse[] = { "\tadd a,e", "\tadc a,e", "\tsbc a,e", "\tsub e",
				"\tand e", "\tor e", "\txor e", "\tcp e", nil };
			int k;

			for(k = 0; opse[k] != nil && !is(at[1], opse[k]); k++)
				;
			if(opse[k] != nil) {
				snprintf(buf, sizeof buf, "%s", opse[k]);
				buf[strlen(buf) - 1] = s[6];
				setline(at[1], buf);
				lines[at[0]].dead = 1;
				changed = 1;
				continue;
			}
		}
		/* ld hl,N / ld c,l / ld b,h (or e, d) with HL dead after: the
		 * pair loaded itself */
		if(seq(i, at, 3) && !strncmp(s, "\tld hl,", 7) && s[7] != '(' &&
		   ((is(at[1], "\tld c,l") && is(at[2], "\tld b,h")) ||
		    (is(at[1], "\tld e,l") && is(at[2], "\tld d,h"))) &&
		   isdead(nextlive(at[2]), MH | ML)) {
			snprintf(buf, sizeof buf, "\tld %s,%s", lines[at[1]].s[4] == 'c' ? "bc" : "de", s + 7);
			setline(at[0], buf);
			lines[at[1]].dead = lines[at[2]].dead = 1;
			changed = 1;
			continue;
		}
		/* inc c / jpnz L / inc b / L: (or e, d) with the flags dead
		 * after: inc bc */
		if(seq(i, at, 3) && (is(i, "\tinc c") || is(i, "\tinc e")) &&
		   !strncmp(lines[at[1]].s, "\tjpnz ", 6) &&
		   is(at[2], s[5] == 'c' ? "\tinc b" : "\tinc d")) {
			char cc[4];
			long target = jumpto(lines[at[1]].s, cc);
			int t = target >= 0 ? findlabel(target) : -1;

			if(t >= 0 && t == nextlive(at[2]) && isdead(t, MF)) {
				setline(at[0], s[5] == 'c' ? "\tinc bc" : "\tinc de");
				lines[at[1]].dead = lines[at[2]].dead = 1;
				changed = 1;
				continue;
			}
		}
		/* push hl / one instruction that leaves HL and the stack alone /
		 * pop hl: the instruction */
		if(is(i, "\tpush hl")) {
			int n2;

			if(seq(i, at, 3) && is(at[2], "\tpop hl") && aside(at[1], MH | ML)) {
				lines[at[0]].dead = lines[at[2]].dead = 1;
				changed = 1;
				continue;
			}
			/* an argument for a register - push hl / pop bc (or de),
			 * with or without one such instruction between, the
			 * call's register mark after the pops: the pair loaded
			 * from HL */
			for(n2 = 2; n2 <= 3; n2++) {
				const char *t;
				int m, j;

				if(!seq(i, at, n2))
					continue;
				t = lines[at[n2 - 1]].s;
				if(strcmp(t, "\tpop bc") != 0 && strcmp(t, "\tpop de") != 0)
					continue;
				for(j = nextlive(at[n2 - 1]); j < nlines && !strncmp(lines[j].s, "\tpop ", 5); j = nextlive(j))
					;
				if(j >= nlines || strncmp(lines[j].s, "\t.zcallreg", 10) != 0)
					continue;
				m = t[5] == 'b' ? MB | MC : MD | ME;
				if(n2 == 3 && !aside(at[1], MH | ML | m))
					continue;
				lines[at[n2 - 1]].dead = 1;
				setline(at[0], t[5] == 'b' ? "\tld c,l" : "\tld e,l");
				insertline(at[0], t[5] == 'b' ? "\tld b,h" : "\tld d,h");
				changed = 1;
				break;
			}
			if(n2 <= 3)
				continue;
		}
		/* a store to a frame byte nothing reads again */
		if(!strncmp(s, "\tld (ix", 8) && sscanf(s, "\tld %63[^,]", x) == 1 &&
		   (c1 = ixcell(x)) >= 0 && zsel_cellsafe[c1] && celldeadfrom(nextlive(i), c1, 0)) {
			lines[i].dead = 1;
			changed = 1;
			continue;
		}
		/* ld a,(hl) / inc hl / ld h,(hl) / ld l,a / ld d,h / ld e,l:
		 * the word at (hl) into DE */
		if(seq(i, at, 6) && is(at[0], "\tld a,(hl)") && is(at[1], "\tinc hl") &&
		   is(at[2], "\tld h,(hl)") && is(at[3], "\tld l,a") && is(at[4], "\tld d,h") &&
		   is(at[5], "\tld e,l") && isdead(nextlive(at[5]), MA | MH | ML)) {
			setline(at[0], "\tld e,(hl)");
			setline(at[2], "\tld d,(hl)");
			lines[at[3]].dead = lines[at[4]].dead = lines[at[5]].dead = 1;
			changed = 1;
			continue;
		}
		/* ld d,h / ld e,l / ld hl,X / add hl,de: DE = X instead */
		if(seq(i, at, 4) && is(at[0], "\tld d,h") && is(at[1], "\tld e,l") &&
		   !strncmp(lines[at[2]].s, "\tld hl,", 7) && lines[at[2]].s[7] != '(' &&
		   is(at[3], "\tadd hl,de") && isdead(nextlive(at[3]), MD | ME)) {
			snprintf(buf, sizeof buf, "\tld de,%s", lines[at[2]].s + 7);
			setline(at[2], buf);
			lines[at[0]].dead = lines[at[1]].dead = 1;
			changed = 1;
			continue;
		}
		/* ld bc,X / add hl,bc with DE dead after: through DE, BC kept
		 * for a home */
		if(seq(i, at, 2) && !strncmp(s, "\tld bc,", 7) && s[7] != '(' &&
		   is(at[1], "\tadd hl,bc") && isdead(nextlive(at[1]), MD | ME | MB | MC)) {
			snprintf(buf, sizeof buf, "\tld de,%s", s + 7);
			setline(at[0], buf);
			setline(at[1], "\tadd hl,de");
			changed = 1;
			continue;
		}
		/* push hl / pop hl: nothing; pop hl / push hl with HL dead after:
		 * the word stays where it is; push hl / pop de: ex de,hl */
		if(seq(i, at, 2) && is(at[0], "\tpush hl") && is(at[1], "\tpop hl")) {
			lines[at[0]].dead = lines[at[1]].dead = 1;
			changed = 1;
			continue;
		}
		if(seq(i, at, 2) && is(at[0], "\tpop hl") && is(at[1], "\tpush hl") &&
		   isdead(nextlive(at[1]), MH | ML)) {
			lines[at[0]].dead = lines[at[1]].dead = 1;
			changed = 1;
			continue;
		}
		if(seq(i, at, 2) && is(at[0], "\tpush hl") && is(at[1], "\tpop de") &&
		   isdead(nextlive(at[1]), MH | ML)) {
			setline(at[0], "\tex de,hl");
			lines[at[1]].dead = 1;
			changed = 1;
			continue;
		}
		/* ld d,h / ld e,l with HL dead after: ex de,hl */
		if(seq(i, at, 2) && is(at[0], "\tld d,h") && is(at[1], "\tld e,l") &&
		   isdead(nextlive(at[1]), MH | ML)) {
			setline(at[0], "\tex de,hl");
			lines[at[1]].dead = 1;
			changed = 1;
			continue;
		}
		/* ld l,X / ld R,l with L dead after: ld R,X (R not H or L; (de)
		 * and (bc) only into A) */
		if(seq(i, at, 2) && !strncmp(s, "\tld l,", 6) && !strncmp(lines[at[1]].s, "\tld ", 4) &&
		   strlen(lines[at[1]].s) == 7 && !strcmp(lines[at[1]].s + 5, ",l") &&
		   strchr("abcde", lines[at[1]].s[4]) != nil &&
		   strcmp(s + 6, (char[]){ lines[at[1]].s[4], 0 }) != 0 &&
		   ((strcmp(s + 6, "(de)") && strcmp(s + 6, "(bc)")) || lines[at[1]].s[4] == 'a') &&
		   isdead(nextlive(at[1]), ML)) {
			snprintf(buf, sizeof buf, "\tld %c,%s", lines[at[1]].s[4], s + 6);
			setline(at[0], buf);
			lines[at[1]].dead = 1;
			changed = 1;
			continue;
		}
		/* ld hl,N / ld R,l with HL dead after: ld R,N */
		if(seq(i, at, 2) && !strncmp(s, "\tld hl,", 7) && isdigit((uchar)s[7]) &&
		   !strncmp(lines[at[1]].s, "\tld ", 4) && strlen(lines[at[1]].s) == 7 &&
		   !strcmp(lines[at[1]].s + 5, ",l") && strchr("abcde", lines[at[1]].s[4]) != nil &&
		   isdead(nextlive(at[1]), MH | ML)) {
			snprintf(buf, sizeof buf, "\tld %c,%ld", lines[at[1]].s[4], strtol(s + 7, nil, 0) & 255);
			setline(at[0], buf);
			lines[at[1]].dead = 1;
			changed = 1;
			continue;
		}
		/* ld l,R / inc hl / ld R,l with HL and flags dead after: inc R */
		if(seq(i, at, 3) && !strncmp(s, "\tld l,", 6) && strlen(s) == 7 &&
		   strchr("abcde", s[6]) != nil &&
		   (is(at[1], "\tinc hl") || is(at[1], "\tinc l") || is(at[1], "\tdec hl") ||
		    is(at[1], "\tdec l"))) {
			snprintf(buf, sizeof buf, "\tld %c,l", s[6]);
			if(is(at[2], buf) && isdead(nextlive(at[2]), MH | ML | MF)) {
				snprintf(buf, sizeof buf, "\t%s %c", lines[at[1]].s[1] == 'i' ? "inc" : "dec", s[6]);
				setline(at[0], buf);
				lines[at[1]].dead = lines[at[2]].dead = 1;
				changed = 1;
				continue;
			}
		}
		/* ld l,(ix+d) / inc hl / ld (ix+d),l: inc (ix+d), and the same
		 * for a word (ld h,(ix+d+1) ... ld (ix+d+1),h) */
		if(seq(i, at, 3) && sscanf(s, "\tld l,%63s", x) == 1 && (c1 = ixcell(x)) >= 0 &&
		   (is(at[1], "\tinc hl") || is(at[1], "\tinc l") || is(at[1], "\tdec hl") ||
		    is(at[1], "\tdec l"))) {
			snprintf(buf, sizeof buf, "\tld %s,l", x);
			if(is(at[2], buf) && isdead(nextlive(at[2]), MH | ML | MF)) {
				snprintf(buf, sizeof buf, "\t%s %s", lines[at[1]].s[1] == 'i' ? "inc" : "dec", x);
				setline(at[0], buf);
				lines[at[1]].dead = lines[at[2]].dead = 1;
				changed = 1;
				continue;
			}
		}
		if(seq(i, at, 5) && sscanf(s, "\tld l,%63s", x) == 1 && (c1 = ixcell(x)) >= 0 &&
		   sscanf(lines[at[1]].s, "\tld h,%63s", y) == 1 && (c2 = ixcell(y)) == c1 + 1 &&
		   is(at[2], "\tinc hl")) {
			char st1[80], st2[80];

			snprintf(st1, sizeof st1, "\tld %s,l", x);
			snprintf(st2, sizeof st2, "\tld %s,h", y);
			if(is(at[3], st1) && is(at[4], st2) && isdead(nextlive(at[4]), MH | ML | MF)) {
				snprintf(buf, sizeof buf, "\tinc %s", x);
				setline(at[0], buf);
				snprintf(buf, sizeof buf, "\tjpnz __z80_L%ld", ++plabel);
				setline(at[1], buf);
				snprintf(buf, sizeof buf, "\tinc %s", y);
				setline(at[2], buf);
				snprintf(buf, sizeof buf, "__z80_L%ld:", plabel);
				setline(at[3], buf);
				lines[at[4]].dead = 1;
				changed = 1;
				continue;
			}
		}
	}
	return changed;
}

/* line i is one instruction that goes on to the next and leaves alone
 * the registers of mask, the stack and SP */
static int
aside(int i, int mask)
{
	const char *t = lines[i].s;
	int rd, wr;
	long target;

	if(t[0] != '\t' || t[1] == '.' || strstr(t, "sp") != nil || !strncmp(t, "\tpush", 5) ||
	   !strncmp(t, "\tpop", 4) || !strncmp(t, "\tcall", 5) || !strcmp(t, "\tex de,hl"))
		return 0;
	return effect(t, &rd, &wr, &target) == KNEXT && ((rd | wr) & mask) == 0;
}

/* H holds register r at line i: an ld h,r above it in its straight
 * run of code, with H and r unchanged since */
static int
hholds(int i, const char *r)
{
	static const int bit[NREG] = { MA, MB, MC, MD, ME, MH, ML };
	char want[16];
	int j, n, rd, wr, k, rb = reg8(r);
	long target;

	if(rb < 0)
		return 0;
	snprintf(want, sizeof want, "\tld h,%s", r);
	for(j = i - 1, n = 0; j >= 0 && n < 16; j--) {
		if(lines[j].dead)
			continue;
		n++;
		if(!strcmp(lines[j].s, want))
			return 1;
		if(lines[j].s[0] != '\t' || !strcmp(lines[j].s, "\tex de,hl"))
			return 0;
		k = effect(lines[j].s, &rd, &wr, &target);
		if(k != KNEXT || (wr & (MH | bit[rb])))
			return 0;
	}
	return 0;
}

/*-- Homes: a frame byte kept in B or C instead --------------------------------*/

/* line i names frame byte c as an operand */
static int
mentions(int i, int c, char ops[][64], int *nops)
{
	char mn[16];
	int j;

	if(!parse(lines[i].s, (long)strlen(lines[i].s), mn, ops, nops))
		return 0;
	for(j = 0; j < *nops; j++)
		if(ixcell(ops[j]) == c)
			return 1;
	return 0;
}

/* the number of lines naming frame byte c when it can live in register r
 * (bit rb), or 0 */
/* the call sequences a home's register is saved around: their first and
 * last lines (".zcall", ".zcallend"; " bc" once saved) */
enum { MaxWraps = 256 };
static int wrapat[MaxWraps][2], nwraps;

/* call line i inside its sequence, with nothing else there touching
 * register rb: the sequence's markers in at[], 1 */
static int
callseq(int i, int rb, int *at)
{
	int j, rd, wr;
	long target;

	for(j = i - 1; j >= 0 && (lines[j].dead || strncmp(lines[j].s, "\t.zcall", 7)); j--)
		;
	if(j < 0 || !strncmp(lines[j].s, "\t.zcallend", 11) || !strcmp(lines[j].s, "\t.zcall -") ||
	   !strncmp(lines[j].s, "\t.zcallreg", 10))
		return 0;	/* not a sequence start, arguments pushed before it, or
				 * arguments in registers */
	at[0] = j;
	for(j = i + 1; j < nlines && (lines[j].dead || strncmp(lines[j].s, "\t.zcall", 7)); j++)
		;
	if(j >= nlines || strncmp(lines[j].s, "\t.zcallend", 11))
		return 0;
	at[1] = j;
	for(j = at[0] + 1; j < at[1]; j++)
		if(j != i && !lines[j].dead &&
		   (effect(lines[j].s, &rd, &wr, &target) == KSTOP || ((rd | wr) & rb)))
			return 0;
	return 1;
}

/* homeok leaves the lines up to this one alone: the pushes of the
 * register parameters, which read the register a home may stay in */
static int homeskip = -1;

static int
homeok(int c, int rb)
{
	char ops[3][64], mn[16];
	int i, j, n = 0, nops, rd, wr, k, w, at[2];
	long target;

	nwraps = 0;

	for(i = homeskip + 1; i < nlines; i++) {
		if(lines[i].dead)
			continue;
		k = effect(lines[i].s, &rd, &wr, &target);
		if(!strcmp(lines[i].s, "\tex de,hl"))
			rd = wr = MD | ME | MH | ML;	/* (effect leaves the swap to its caller) */
		if(mentions(i, c, ops, &nops)) {
			parse(lines[i].s, (long)strlen(lines[i].s), mn, ops, &nops);
			if(k == KSTOP || ((rd | wr) & rb))
				return 0;
			for(j = 0; j < nops; j++)
				if(ixcell(ops[j]) != c && (opregs(ops[j]) & ~MALL || pair(ops[j], &w, &w) ||
				   !strcmp(ops[j], "ix") || !strcmp(ops[j], "iy")))
					return 0;	/* a word */
			/* a write: what the code itself keeps in r is dead here */
			if(ixcell(ops[0]) == c && strcmp(mn, "cp") && strcmp(mn, "bit") &&
			   !isdead(i, rb))
				return 0;
			n++;
			continue;
		}
		/* the word below it, read or written as one */
		for(j = 0; j < nops && k != KSTOP && parse(lines[i].s, (long)strlen(lines[i].s), mn, ops, &nops); j++)
			if(ixcell(ops[j]) == c - 1 && j < nops && (pair(ops[1 - j], &w, &w) ||
			   !strcmp(ops[1 - j], "ix") || !strcmp(ops[1 - j], "iy")))
				return 0;
		if((k == KSTOP && lines[i].s[0] == '\t') || ((rd | wr) & rb)) {
			if(celldeadfrom(nextlive(i), c, 0))
				continue;
			/* live across a call: saved around its sequence */
			if(k != KNEXT || strncmp(lines[i].s, "\tcall ", 6) || !callseq(i, rb, at) ||
			   nwraps == MaxWraps)
				return 0;
			if(strcmp(lines[at[0]].s, "\t.zcall bc")) {
				wrapat[nwraps][0] = at[0];
				wrapat[nwraps][1] = at[1];
				nwraps++;
			}
		}
	}
	/* a line naming it saves two bytes, a save costs two */
	return n - nwraps;
}

static void
sethome(int c, const char *r)
{
	char ops[3][64], mn[16], buf[160], name[16], *p;
	int i, nops;

	cellname(c, name, sizeof name);
	for(i = 0; i < nlines; i++) {
		if(lines[i].dead || !mentions(i, c, ops, &nops))
			continue;
		p = strstr(lines[i].s, name);
		snprintf(buf, sizeof buf, "%.*s%s%s", (int)(p - lines[i].s), lines[i].s, r, p + strlen(name));
		setline(i, buf);
		parse(lines[i].s, (long)strlen(lines[i].s), mn, ops, &nops);
		if(!strcmp(mn, "ld") && nops == 2 && !strcmp(ops[0], ops[1]))
			lines[i].dead = 1;
	}
}

/* frame byte c is stepped down by a loop: dec (ix+d) / jpnz */
static int
loopcounter(int c)
{
	char name[16], buf[32];
	int i, j;

	cellname(c, name, sizeof name);
	snprintf(buf, sizeof buf, "\tdec %s", name);
	for(i = 0; i < nlines; i++)
		if(!lines[i].dead && !strcmp(lines[i].s, buf) && (j = nextlive(i)) < nlines &&
		   !strncmp(lines[j].s, "\tjpnz ", 6))
			return 1;
	return 0;
}

/* a new line after line i */
static void
insertline(int i, const char *text)
{
	lines = realloc(lines, (nlines + 1) * sizeof *lines);
	if(lines == nil)
		abort();
	memmove(&lines[i + 2], &lines[i + 1], (nlines - i - 1) * sizeof *lines);
	nlines++;
	lines[i + 1].s = strdup((char*)text);
	lines[i + 1].dead = 0;
	lines[i + 1].loc = 0;
	lines[i + 1].entrymove = 0;
}

/* the last line of the start of the IX frame - push ix / ld ix,0 / add
 * ix,sp and the pushes of the parameters that arrive in registers (BC, DE,
 * HL, in this order) - or -1 */
static int
pushend(void)
{
	static const char *const regpush[3] = { "\tpush bc", "\tpush de", "\tpush hl" };
	int i, k, at[3];

	for(i = 0; i < nlines; i++)
		if(!lines[i].dead && lines[i].s[0] == '\t' && lines[i].s[1] != '.')
			break;
	if(i == nlines || !seq(i, at, 3) || !is(at[0], "\tpush ix") || !is(at[1], "\tld ix,0") ||
	   !is(at[2], "\tadd ix,sp"))
		return -1;
	i = at[2];
	for(k = 0; k < 3 && zsel_cellentry[256 - 2 * (k + 1)] != 0 && nextlive(i) < nlines &&
	    is(nextlive(i), regpush[k]); k++)
		i = nextlive(i);
	return i;
}

/* the last line of the code that makes the IX frame (the start, the moves
 * of register parameters to their homes, then the locals: ld hl,-n / add
 * hl,sp / ld sp,hl), or -1 */
static int
frameend(void)
{
	int i, res[3];

	i = pushend();
	if(i < 0)
		return -1;
	/* (the moves of such parameters to their homes come here) */
	while(nextlive(i) < nlines && strlen(lines[nextlive(i)].s) == 7 &&
	      !strncmp(lines[nextlive(i)].s, "\tld ", 4) && lines[nextlive(i)].s[5] == ',' &&
	      strchr("bcde", lines[nextlive(i)].s[4]) != nil && strchr("bcdehl", lines[nextlive(i)].s[6]) != nil &&
	      lines[nextlive(i)].entrymove)
		i = nextlive(i);
	if(nextlive(i) < nlines && seq(nextlive(i), res, 3) &&
	   !strncmp(lines[res[0]].s, "\tld hl,-", 8) && is(res[1], "\tadd hl,sp") &&
	   is(res[2], "\tld sp,hl"))
		return res[2];
	return i;
}

/*
 * B and C are saved around the calls a home lives across; D and E, the
 * selector's own scratch, serve where nothing else touches them while the
 * byte is live, with no call there.  A byte of a parameter is loaded into
 * its home once, after the frame is made: worth it from the second line
 * that names it (the load takes three bytes, each line gives back two).
 */
static void
homes(void)
{
	static const struct { const char *name; int bit; } regs[] = {
		{ "c", MC }, { "b", MB }, { "e", ME }, { "d", MD }
	};
	enum { NHOME = 4 };
	int used[NHOME] = { 0, 0, 0, 0 }, c, r, n, best, bestc, bestr, fe;
	char buf[64], name[16];
	static uchar homed[NCELL];
	int pe, entrymask = 0, x;

	memset(homed, 0, sizeof homed);
	/* the registers parameters arrive in.  The function pushes them first
	 * thing, so after that each is free like any other - for a local, or
	 * for a byte loaded from the stack; the byte that arrives in one may
	 * stay there; and a byte that arrives in another register is moved,
	 * right after the pushes, only to a register no parameter arrives in
	 * (the moves then never write what another one reads) */
	for(c = 0; c < 256; c++)
		for(r = 0; r < NHOME; r++)
			if(zsel_cellentry[c] == regs[r].name[0])
				entrymask |= regs[r].bit;
	/* first, a parameter's byte stays in the register it arrives in when
	 * that works: it costs nothing, and the two bytes of a word stay a
	 * pair (ld a,(bc), inc bc) */
	pe = pushend();
	for(c = 0; c < 256 && pe >= 0; c++) {
		if(!zsel_cellsafe[c] || (x = zsel_cellentry[c]) == 0)
			continue;
		for(r = 0; r < NHOME; r++)
			if(regs[r].name[0] == x)
				break;
		if(r == NHOME || used[r])
			continue;
		homeskip = pe;
		n = homeok(c, regs[r].bit);
		homeskip = -1;
		if(n <= 0 || (r >= 2 && nwraps > 0))
			continue;
		for(n = 0; n < nwraps; n++) {
			setline(wrapat[n][0], "\t.zcall bc");
			setline(wrapat[n][1], "\t.zcallend bc");
		}
		sethome(c, regs[r].name);
		zsel_cellsafe[c] = 0;
		homed[c] = 1;
		used[r] = 1;
	}
	for(;;) {
		best = 0;
		bestc = bestr = -1;
		fe = frameend();
		pe = pushend();
		for(c = 0; c < NCELL; c++) {
			if(!zsel_cellsafe[c] || (c >= 256 && (c < 256 + 4 || fe < 0)))
				continue;
			x = c < 256 ? zsel_cellentry[c] : 0;
			if(x != 0 && pe < 0)
				continue;
			for(r = 0; r < NHOME; r++) {
				if(used[r])
					continue;
				homeskip = x != 0 ? pe : -1;
				n = homeok(c, regs[r].bit);
				homeskip = -1;
				if(r >= 2 && nwraps > 0)
					continue;
				if(x != 0 && regs[r].name[0] != x) {
					/* moved there on entry (one byte) */
					if((regs[r].bit & entrymask) || !isdead(nextlive(pe), regs[r].bit))
						continue;
					n -= 1;
				}
				if(c >= 256) {
					/* live from the entry: nothing else there */
					if(!isdead(nextlive(fe), regs[r].bit))
						continue;
					n -= 2;
				}
				/* a loop's counter in B: one byte less (DJNZ) */
				if(n > 0 && r == 1 && loopcounter(c))
					n++;
				if(n > best) {
					best = n;
					bestc = c;
					bestr = r;
				}
			}
		}
		if(bestc < 0)
			break;
		x = bestc < 256 ? zsel_cellentry[bestc] : 0;
		homeskip = x != 0 ? pe : -1;
		homeok(bestc, regs[bestr].bit);
		homeskip = -1;
		for(n = 0; n < nwraps; n++) {
			setline(wrapat[n][0], "\t.zcall bc");
			setline(wrapat[n][1], "\t.zcallend bc");
		}
		sethome(bestc, regs[bestr].name);
		if(bestc >= 256) {
			cellname(bestc, name, sizeof name);
			snprintf(buf, sizeof buf, "\tld %s,%s", regs[bestr].name, name);
			insertline(fe, buf);
		} else if(x != 0 && regs[bestr].name[0] != x) {
			snprintf(buf, sizeof buf, "\tld %s,%c", regs[bestr].name, x);
			insertline(pe, buf);
			lines[pe + 1].entrymove = 1;
		}
		zsel_cellsafe[bestc] = 0;
		homed[bestc] = 1;
		used[bestr] = 1;
	}
	/*
	 * What still goes through IX: when it is only bytes of parameters,
	 * and each can have one of the registers left (with no call to save
	 * it around), they go there too, however few lines name them - the
	 * function then needs no frame (zsel_trimframe).
	 */
	{
		char ops[3][64], mn[16];
		int want[NHOME], wantr[NHOME], nwant = 0, taken[NHOME], i, j, nops, k;

		fe = frameend();
		pe = pushend();
		if(fe < 0)
			return;
		memcpy(taken, used, sizeof taken);
		for(i = 0; i < nlines; i++) {
			if(lines[i].dead || !parse(lines[i].s, (long)strlen(lines[i].s), mn, ops, &nops))
				continue;
			for(j = 0; j < nops; j++) {
				c = ixcell(ops[j]);
				if(c < 0 || homed[c])
					continue;
				for(k = 0; k < nwant && want[k] != c; k++)
					;
				if(k < nwant)
					continue;
				if((c < 256 + 4 && (c >= 256 || zsel_cellentry[c] == 0)) ||
				   !zsel_cellsafe[c] || nwant == NHOME)
					return;
				want[nwant++] = c;
			}
		}
		if(nwant == 0)
			return;
		for(k = 0; k < nwant; k++) {
			x = want[k] < 256 ? zsel_cellentry[want[k]] : 0;
			/* where it arrives, when that is a home; else a register
			 * no parameter arrives in */
			for(r = 0; r < NHOME; r++) {
				if(taken[r] || (x != 0 && regs[r].name[0] != x))
					continue;
				homeskip = x != 0 ? pe : -1;
				n = homeok(want[k], regs[r].bit);
				homeskip = -1;
				if(n > 0 && nwraps == 0 && (x != 0 || isdead(nextlive(fe), regs[r].bit)))
					break;
			}
			if(r == NHOME && x != 0)
				for(r = 0; r < NHOME; r++) {
					if(taken[r] || (regs[r].bit & entrymask))
						continue;
					homeskip = pe;
					n = homeok(want[k], regs[r].bit);
					homeskip = -1;
					if(n > 0 && nwraps == 0 && isdead(nextlive(pe), regs[r].bit))
						break;
				}
			if(r == NHOME)
				return;
			taken[r] = 1;
			wantr[k] = r;
		}
		for(k = 0; k < nwant; k++) {
			x = want[k] < 256 ? zsel_cellentry[want[k]] : 0;
			sethome(want[k], regs[wantr[k]].name);
			if(x == 0) {
				cellname(want[k], name, sizeof name);
				snprintf(buf, sizeof buf, "\tld %s,%s", regs[wantr[k]].name, name);
				insertline(frameend(), buf);
			} else if(regs[wantr[k]].name[0] != x) {
				snprintf(buf, sizeof buf, "\tld %s,%c", regs[wantr[k]].name, x);
				insertline(pe, buf);
				lines[pe + 1].entrymove = 1;
			}
			zsel_cellsafe[want[k]] = 0;
		}
	}
}

/*-- Values across labels -------------------------------------------------------*/

typedef struct {
	int reg[NREG];
	int cell[NCELL];
} State;

static void
save(State *st)
{
	memcpy(st->reg, reg, sizeof reg);
	memcpy(st->cell, cell, sizeof cell);
}

/* what the state and st agree on */
static void
meet(const State *st)
{
	int r;

	for(r = 0; r < NREG; r++)
		if(reg[r] != st->reg[r])
			reg[r] = freshid();
	for(r = 0; r < NCELL; r++)
		if(cell[r] != st->cell[r])
			cell[r] = 0;
}

/* an unconditional jump or a return: nothing falls through it */
static int
stops(const char *s)
{
	char cc[4];

	return (jumpto(s, cc) >= 0 && cc[0] == 0) || !strcmp(s, "\tret") || !strcmp(s, "\tjphl") ||
		!strncmp(s, "\tjp ", 4) || !strncmp(s, "\tjr ", 4) || !strcmp(s, "\tjp (hl)") ||
		!strcmp(s, "\treti") || !strcmp(s, "\tretn");
}

/*
 * The value tracking of step() over the function's lines: at a label that
 * only jumps from above reach (and the line before, falling through), what
 * every way in agrees on; at any other label, nothing.
 */
static void
valuepass(void)
{
	State **snap;
	char mn[16], ops[3][64], cc[4], name[32];
	int *safe, i, j, k, nops, opaque = 0, reach = 1;
	long n, maxl = -1;
	const char *p;
	size_t len;

	for(i = 0; i < nlines; i++)
		if((n = labelof(lines[i].s)) > maxl)
			maxl = n;
	snap = calloc(nlines + 1, sizeof *snap);
	safe = calloc(maxl + 2 > 0 ? maxl + 2 : 1, sizeof *safe);
	if(snap == nil || safe == nil)
		abort();
	/* a label every reference to which is a jump from above */
	for(i = 0; i < nlines; i++)
		if((n = labelof(lines[i].s)) >= 0 && n <= maxl)
			safe[n] = 1;
	for(i = 0; i < nlines; i++) {
		if(!strncmp(lines[i].s, "\t.relax off", 11))
			opaque = 1;
		else if(!strncmp(lines[i].s, "\t.relax on", 10))
			opaque = 0;
		if(labelof(lines[i].s) >= 0)
			continue;
		for(p = strstr(lines[i].s, "__z80_L"); p != nil; p = strstr(p + 1, "__z80_L")) {
			n = strtol(p + 7, nil, 10);
			if(n < 0 || n > maxl || !safe[n])
				continue;
			j = findlabel(n);
			if(opaque || j < 0 || j < i || jumpto(lines[i].s, cc) != n || lines[i].dead)
				safe[n] = 0;
		}
	}
	nextid = 0;
	forget();
	opaque = 0;
	for(i = 0; i < nlines; i++) {
		const char *s = lines[i].s;

		if(lines[i].dead)
			continue;
		if((n = labelof(s)) >= 0) {
			if(n > maxl || !safe[n]) {
				forget();
				reach = 1;
				continue;
			}
			/* the jumps to it, all above, met with the way through */
			len = (size_t)snprintf(name, sizeof name, "__z80_L%ld", n);
			k = !reach;
			for(j = 0; j < i; j++) {
				if(lines[j].dead || snap[j] == nil || jumpto(lines[j].s, cc) != n)
					continue;
				if(k) {
					memcpy(reg, snap[j]->reg, sizeof reg);
					memcpy(cell, snap[j]->cell, sizeof cell);
					k = 0;
				} else
					meet(snap[j]);
			}
			USED(len);
			if(k)
				forget();	/* nothing reaches it */
			reach = 1;
			continue;
		}
		if(s[0] != '\t') {
			forget();	/* another label */
			reach = 1;
			continue;
		}
		if(s[1] == '.') {
			if(!strncmp(s, "\t.relax off", 11))
				opaque = 1;
			else if(!strncmp(s, "\t.relax on", 10))
				opaque = 0;
			if(strncmp(s, "\t.loc", 5) != 0 && strncmp(s, "\t.zcall", 7) != 0)
				forget();
			continue;
		}
		if(opaque || !parse(s, (long)strlen(s), mn, ops, &nops)) {
			forget();
			reach = 1;
			continue;
		}
		if(step(mn, ops, nops)) {
			lines[i].dead = 1;	/* moves a value to where it is */
			continue;
		}
		if(jumpto(s, cc) >= 0) {
			snap[i] = malloc(sizeof(State));
			if(snap[i] == nil)
				abort();
			save(snap[i]);
		}
		reach = !stops(s);
	}
	for(i = 0; i < nlines; i++)
		free(snap[i]);
	free(snap);
	free(safe);
}

static long
zpatterns(char *text, long len)
{
	int k;

	loadlines(text, len);
	valuepass();
	while(patternpass())
		;
	homes();
	while(patternpass())
		;
	/* with the homes in place: the same value again in two registers */
	valuepass();
	while(patternpass())
		;
	/* dec b / jpnz with the flags dead after: one instruction, DJNZ where
	 * the processor has it and the label is within reach (last: no pass
	 * above knows it) */
	for(k = 0; k < nlines; k++) {
		int j, t;
		char cc[4], buf[64];
		long target;

		if(lines[k].dead || strcmp(lines[k].s, "\tdec b") != 0 || (j = nextlive(k)) >= nlines ||
		   strncmp(lines[j].s, "\tjpnz ", 6) != 0 || (target = jumpto(lines[j].s, cc)) < 0 ||
		   (t = findlabel(target)) < 0 || !isdead(nextlive(j), MF) || !isdead(t, MF))
			continue;
		snprintf(buf, sizeof buf, "\tdjpnz __z80_L%ld", target);
		setline(k, buf);
		lines[j].dead = 1;
	}
	/* the call sequences' marks: a save of BC around one; the marks
	 * stay for the outlining (zsel_outline), zsel_print drops them */
	for(k = 0; k < nlines; k++)
		if(!lines[k].dead && !strcmp(lines[k].s, "\t.zcall bc"))
			setline(k, "\tpush bc\n\t.zcall");
		else if(!lines[k].dead && !strcmp(lines[k].s, "\t.zcallend bc"))
			setline(k, "\t.zcallend\n\tpop bc");
	return storelines(text);
}

/*
 * The peephole pass over text[0..len): the function's instructions,
 * compacted in place; returns the new length.
 */
long
zsel_peephole(char *text, long len)
{
	len = zflow(text, len);
	return zpatterns(text, len);
}

/*
 * The IX frame of a function, trimmed to what its text uses: the locals'
 * reservation when nothing reads (ix-d) any more (the peephole pass dropped
 * the stores of the temporaries that had cells there), and the whole frame
 * when nothing reads (ix+d) either.  Text[0..len), the function's; returns
 * the new length.
 */
static long
cut(char *text, long len, long at, long n)
{
	memmove(text + at, text + at + n, len - at - n);
	return len - n;
}

static long replace(char *text, long len, char *at, long n, const char *with);

long
zsel_trimframe(char *text, long len)
{
	static const char enter[] = "\tpush ix\n\tld ix,0\n\tadd ix,sp\n";
	static const char leave[] = "\tld sp,ix\n\tpop ix\n";
	static const char *const regpush[3] = { "\tpush bc\n", "\tpush de\n", "\tpush hl\n" };
	char *p, *e, *q, *r0;
	long at, reserve, pushes, moves;
	int locals, args, kk;

	text[len] = 0;
	p = strstr(text, enter);
	if(p == nil)
		return len;
	e = p + strlen(enter);
	/* the parameters that arrive in registers, pushed first thing, and
	 * the moves of those that have a home in another register */
	pushes = moves = 0;
	for(kk = 0; kk < 3 && zsel_cellentry[256 - 2 * (kk + 1)] != 0 &&
	    strncmp(e + pushes, regpush[kk], strlen(regpush[kk])) == 0; kk++)
		pushes += (long)strlen(regpush[kk]);
	if(pushes > 0)
		for(q = e + pushes; strncmp(q, "\tld ", 4) == 0 && q[4] != 0 && strchr("bcde", q[4]) != nil &&
		    q[5] == ',' && q[6] != 0 && strchr("bcdehl", q[6]) != nil && q[7] == '\n'; q += 8)
			moves += 8;
	r0 = e + pushes + moves;
	/* the reservation: ld hl,-n / add hl,sp / ld sp,hl */
	reserve = 0;
	if(strncmp(r0, "\tld hl,-", 8) == 0) {
		q = strchr(r0, '\n');
		if(q != nil && strncmp(q + 1, "\tadd hl,sp\n\tld sp,hl\n", 21) == 0)
			reserve = q + 1 + 21 - r0;
	}
	/* anything else that reaches the frame through IX, or moves SP */
	locals = 0;
	args = 0;
	for(q = r0 + reserve; (q = strstr(q, "ix")) != nil; q += 2) {
		if(q >= text + 1 && q[-1] == '(' && q[2] == '-')
			locals = 1;
		else if(q >= text + 1 && q[-1] == '(' && q[2] == '+')
			args = 1;
		else if(strncmp(q - 7, leave, strlen(leave)) == 0 || strncmp(q - 5, "\tpop ix\n", 8) == 0)
			;
		else
			return len;	/* IX itself: keep everything */
	}
	if(strstr(r0 + reserve, "\t.byte") != nil || strstr(r0 + reserve, "ld sp,hl") != nil)
		return len;	/* frame helpers, a moving SP */
	if(locals)
		return len;
	/* no local is read: neither the reservation nor the pushed
	 * parameters are needed */
	if(reserve > 0)
		len = cut(text, len, r0 - text, reserve);
	if(pushes > 0)
		len = cut(text, len, e - text, pushes);
	at = e - text;
	(void)at;
	if(args) {
		/*
		 * The frame serves only to load bytes of the parameters into
		 * their homes, right after it is made: they are fetched from
		 * the stack instead (the first parameter is at SP+2), and the
		 * function has no frame.  A word at SP+2 into BC or DE: pop the
		 * return address, pop the word, push both back.
		 */
		struct { char r; int d; } ld[8], t;
		char fetch[256], *b, *w;
		int nld = 0, k, m, d, prev;

		text[len] = 0;
		b = e + moves;
		while(nld < 8 && strncmp(b, "\tld ", 4) == 0 && strchr("bcde", b[4]) != nil &&
		      strncmp(b + 5, ",(ix+", 5) == 0) {
			d = (int)strtol(b + 10, &w, 10);
			if(w == b + 10 || w[0] != ')' || w[1] != '\n' || d < 4 || d > 16)
				break;
			ld[nld].r = b[4];
			ld[nld].d = d;
			nld++;
			b = w + 2;
		}
		if(nld == 0 || strstr(b, "(ix") != nil)
			return len;
		for(k = 1; k < nld; k++)
			for(m = k; m > 0 && ld[m - 1].d > ld[m].d; m--) {
				t = ld[m];
				ld[m] = ld[m - 1];
				ld[m - 1] = t;
			}
		w = fetch;
		k = 0;
		if(nld >= 2 && ld[0].d == 4 && ld[1].d == 5 &&
		   ((ld[0].r == 'c' && ld[1].r == 'b') || (ld[0].r == 'e' && ld[1].r == 'd'))) {
			const char *rr = ld[0].r == 'c' ? "bc" : "de";

			w += sprintf(w, "\tpop hl\n\tpop %s\n\tpush %s\n\tpush hl\n", rr, rr);
			k = 2;
		}
		if(k < nld) {
			w += sprintf(w, "\tld hl,%d\n\tadd hl,sp\n", ld[k].d - 2);
			for(prev = ld[k].d; k < nld; k++) {
				for(; prev < ld[k].d; prev++)
					w += sprintf(w, "\tinc hl\n");
				w += sprintf(w, "\tld %c,(hl)\n", ld[k].r);
			}
		}
		len = replace(text, len, e + moves, b - (e + moves), fetch);
		len = cut(text, len, p - text, e - p);
		for(;;) {
			text[len] = 0;
			q = strstr(text, leave);
			if(q == nil)
				break;
			len = cut(text, len, q - text, strlen(leave));
		}
		return len;
	}
	/* no frame at all */
	text[len] = 0;
	len = cut(text, len, p - text, strlen(enter));
	for(;;) {
		text[len] = 0;
		q = strstr(text, leave);
		if(q == nil)
			break;
		len = cut(text, len, q - text, strlen(leave));
	}
	return len;
}

/*
 * The IX frame made and dropped by the runtime's calls (rtsoft_enter.s):
 * three bytes for the eight of the frame, four (the size in a byte after
 * the call) or six for those and the five of the locals' reservation,
 * three for the five of each return.  Text[0..len), the
 * function's, after zsel_trimframe; returns the new length.
 */
static long
replace(char *text, long len, char *at, long n, const char *with)
{
	long w = (long)strlen(with);

	memmove(at + w, at + n, len - (at - text) - n);
	memcpy(at, with, w);
	return len - n + w;
}

long
zsel_framecalls(char *text, long len)
{
	static const char enter[] = "\tpush ix\n\tld ix,0\n\tadd ix,sp\n";
	static const char leave[] = "\tld sp,ix\n\tpop ix\n\tret\n";
	char *p, *q, *e, buf[64];
	long n;

	text[len] = 0;
	p = strstr(text, enter);
	if(p == nil)
		return len;
	e = p + strlen(enter);
	if(zsel_cellentry[254] != 0 && strncmp(e, "\tpush ", 6) == 0)
		/* parameters in registers, pushed next: the helper that
		 * keeps every register */
		len = replace(text, len, p, (long)strlen(enter), "\tcall __z80_enterr\n");
	else if(strncmp(e, "\tld hl,-", 8) == 0 && (q = strchr(e, '\n')) != nil &&
	   strncmp(q + 1, "\tadd hl,sp\n\tld sp,hl\n", 21) == 0 && q - e < 24) {
		n = strtol(e + 8, nil, 10);
		if(n >= 1 && n <= 255)
			/* the size in the byte after the call */
			snprintf(buf, sizeof buf, "\tcall __z80_enterb\n\t.byte %ld\n", n);
		else
			snprintf(buf, sizeof buf, "%.*s\n\tcall __z80_enter\n", (int)(q - e), e);
		len = replace(text, len, p, q + 1 + 21 - p, buf);
	} else
		len = replace(text, len, p, (long)strlen(enter), "\tcall __z80_enter0\n");
	for(n = 0; ; ) {
		text[len] = 0;
		q = strstr(text + n, leave);
		if(q == nil)
			break;
		len = replace(text, len, q, (long)strlen(leave), "\tjp __z80_leave\n");
		n = q - text;
	}
	return len;
}
