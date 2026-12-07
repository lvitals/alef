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
 * Outlining: the Z80 family's code, written for size.  A sequence of
 * instructions found more than once in a unit's text becomes one routine,
 * each copy a CALL to it - when the bytes saved pay for the CALLs and the
 * RET.  A CALL moves only SP, so a sequence can go when nothing in it
 * reaches the stack by SP: its pushes and pops balance (none pops what was
 * pushed before it), no SP arithmetic or EX (SP), no jump, label or
 * return, no call but to a runtime routine taking its arguments in
 * registers (one followed by .byte operands reads its return address),
 * nothing of inline assembly (between .relax off and on).  A runtime
 * routine's .byte operands go with its CALL.
 *
 * A call of a function, its arguments on the stack, goes with the whole
 * of its sequence (the selector's .zcall and .zcallend marks): the pushes
 * of its arguments, the CALL and the pops after it.
 *
 * A sequence that ends the way out - RET, or a JP - is a routine reached
 * by a JP: no return address, so anything but a label or a jump may come
 * before its end.
 */

enum {
	MaxRun = 32,		/* the longest sequence looked for */
	MinGain = 1		/* bytes a routine must save */
};

typedef struct {
	char *s;		/* the line, without its newline */
	int id;			/* equal lines, equal ids */
	int size;		/* the instruction's bytes, about */
	int ok;			/* may be in a routine (2: a call of a function,
				 * with its sequence only) */
	int tok;		/* may be in a tail routine (before its end) */
	int tend;		/* may end one: RET, JP */
	int used;		/* already in one */
	int depth;		/* pushes minus pops before it, in its run */
	int run;		/* its run of lines that may be (-1 none) */
	int trun;		/* the same for tail routines */
	int call;		/* outlined: first line of a copy, routine n + 1 */
	long loc;		/* -g: the source line from this line on (0: the
				 * same); a "\t.loc n" line is not one of these */
} OLine;

static OLine *ol;
static int nol;
static int spframe;	/* the frames are SP's: a frame helper's .byte is a
			 * distance from SP, which a CALL moves */

/* runtime routines the selector calls with their arguments in registers
 * or memory, or in .byte operands after the CALL - never on the stack
 * (the runtime's own routines take them there, from Alef code) */
static const char *const regcall[] = {
	"__z80_mul16", "__z80_sdiv16", "__z80_udiv16", "__z80_ladd", "__z80_lsub",
	"__z80_ulmul", "__z80_ldiv", "__z80_uldiv", "__z80_lmod", "__z80_ulmod",
	"__z80_lneg", "__z80_lcmp", "__z80_lscmp", "__z80_hl2accs", "__z80_hl2accu",
	"__z80_acc2op", "__z80_dadd", "__z80_dsub", "__z80_dmul", "__z80_ddiv",
	"__z80_dcmp", "__z80_dneg", "__z80_d2f", "__z80_f2d", "__z80_d2i", "__z80_i2d",
	"__z80_u2d",
	/* the frame helpers: IX, and their .byte operands after the call */
	"__z80_lda8", "__z80_ldo8", "__z80_lda4u", "__z80_lda4s", "__z80_ldo4u",
	"__z80_ldo4s", "__z80_sta8", "__z80_sta4", "__z80_ldk8", "__z80_ldw",
	"__z80_ldwde", "__z80_stw", nil
};

static int
startswith(const char *s, const char *p)
{
	return strncmp(s, p, strlen(p)) == 0;
}

/* the bytes of an instruction line, near enough to weigh a routine */
static int
isize(const char *s)
{
	const char *a;

	if(strstr(s, "(ix") != nil || strstr(s, "(iy") != nil)
		return startswith(s, "\tld (i") && (a = strchr(s, ',')) != nil &&
			(isdigit((uchar)a[1]) || a[1] == '-') ? 4 : 3;
	if(startswith(s, "\tcall ") || startswith(s, "\tlda ") || startswith(s, "\tsta "))
		return 3;
	if(startswith(s, "\tld hl,") || startswith(s, "\tld de,") || startswith(s, "\tld bc,")) {
		a = s + 7;
		if(*a == '(')
			return s[5] == 'h' ? 3 : 4;
		if(!strcmp(a, "hl") || !strcmp(a, "ix") || !strcmp(a, "iy") || !strcmp(a, "sp"))
			return 2;
		return 3;
	}
	if(startswith(s, "\tld ") && (a = strchr(s, ',')) != nil && !strcmp(a, ",hl") &&
	   s[4] != '(' && s[5] != ',')
		return 3;	/* ld nn,hl */
	if(startswith(s, "\tld ") && (a = strchr(s, ',')) != nil &&
	   (isdigit((uchar)a[1]) || a[1] == '-'))
		return 2;
	if((startswith(s, "\tcp ") || startswith(s, "\tand ") || startswith(s, "\tor ") ||
	    startswith(s, "\txor ") || startswith(s, "\tsub ") || startswith(s, "\tadd a,")) &&
	   (a = strrchr(s, ' ')) != nil && (isdigit((uchar)a[1]) || a[1] == '-' ||
	   ((a = strchr(s, ',')) != nil && isdigit((uchar)a[1]))))
		return 2;
	if(startswith(s, "\tsbc hl") || startswith(s, "\tadc hl") || startswith(s, "\tneg") ||
	   startswith(s, "\tsrl ") || startswith(s, "\tsra ") || startswith(s, "\trr ") ||
	   startswith(s, "\trl ") || startswith(s, "\tsla ") || startswith(s, "\tbit ") ||
	   startswith(s, "\tset ") || startswith(s, "\tres ") || startswith(s, "\tldir"))
		return 2;
	return 1;
}

/* an instruction line that may be part of a routine (the line after it
 * in next, for a .byte operand) */
static int
outlinable(const char *s, const char *next)
{
	int k;

	if(s[0] != '\t' || s[1] == '.' || !isalpha((uchar)s[1]))
		return 0;
	if(startswith(s, "\tj") || startswith(s, "\tret") || startswith(s, "\tdj") ||
	   startswith(s, "\trst") || startswith(s, "\thalt") || startswith(s, "\texsphl") ||
	   strstr(s, "(sp)") != nil || strstr(s, ",sp") != nil || startswith(s, "\tld sp") ||
	   startswith(s, "\tinc sp") || startswith(s, "\tdec sp") || startswith(s, "\tpea ") ||
	   startswith(s, "\tdi") || startswith(s, "\tei") || startswith(s, "\tsthl ") ||
	   strstr(s, "__z80_L") != nil)
		return 0;
	if(startswith(s, "\tcall ")) {
		if(spframe && next != nil && startswith(next, "\t.byte"))
			return 0;
		for(k = 0; regcall[k] != nil; k++)
			if(!strcmp(s + 6, regcall[k]))
				return 1;
		if(startswith(s, "\tcall __z80_"))
			return 0;	/* the runtime's own, arguments on the stack */
		return 2;	/* arguments on the stack: with its sequence */
	}
	return 1;
}

/* a call sequence's mark: not code */
static int
mark(const char *s)
{
	return startswith(s, "\t.zcall");
}

/* a line a tail routine may hold before its end: any instruction but a
 * jump or a return, a .byte operand */
static int
tailable(const char *s)
{
	if(startswith(s, "\t.byte") || mark(s))
		return 1;
	if(s[0] != '\t' || s[1] == '.' || !isalpha((uchar)s[1]))
		return 0;
	return !startswith(s, "\tj") && !startswith(s, "\tret") && !startswith(s, "\tdj") &&
		!startswith(s, "\trst") && !startswith(s, "\thalt") && !startswith(s, "\tcall __z80_enter");
}

/* RET, or an unconditional JP (not a JR: moved, it may not reach): the
 * end of a tail routine */
static int
tailend(const char *s)
{
	return !strcmp(s, "\tret") || (startswith(s, "\tjp ") && strchr(s, '(') == nil &&
		strchr(s, ',') == nil);
}

static int
popline(const char *s)
{
	return startswith(s, "\tpop ");
}

static int
pushline(const char *s)
{
	return startswith(s, "\tpush ");
}

/*-- equal lines: an id each ---------------------------------------------------*/

static char **idtab;
static int nidtab, capid;

static unsigned
strhash(const char *s)
{
	unsigned h = 2166136261u;

	for(; *s; s++)
		h = (h ^ (uchar)*s) * 16777619u;
	return h;
}

static int
lineid(const char *s)
{
	unsigned h = strhash(s) & (unsigned)(capid - 1);

	while(idtab[h] != nil) {
		if(!strcmp(idtab[h], s))
			return (int)h;
		h = (h + 1) & (unsigned)(capid - 1);
	}
	idtab[h] = (char*)s;
	nidtab++;
	return (int)h;
}

/*-- the windows of one length, grouped by their lines ------------------------*/

typedef struct {
	int at;			/* first line */
	unsigned h;
} Win;

static int
wincmp(const void *a, const void *b)
{
	const Win *x = a, *y = b;

	if(x->h != y->h)
		return x->h < y->h ? -1 : 1;
	return x->at < y->at ? -1 : x->at > y->at;
}

static int wl;

static int
sameseq(int a, int b)
{
	int k;

	for(k = 0; k < wl; k++)
		if(ol[a + k].id != ol[b + k].id)
			return 0;
	return 1;
}

static int tail;	/* looking for tail routines */

/* the call at line a+k of the window at a: its whole sequence in the
 * window, from a .zcall (arguments not pushed before it) to its .zcallend */
static int
insequence(int a, int k)
{
	int m, depth;

	for(m = k - 1, depth = 0; m >= 0; m--) {
		const char *s = ol[a + m].s;

		if(startswith(s, "\t.zcallend"))
			depth++;
		else if(startswith(s, "\t.zcall")) {
			if(depth == 0) {
				if(strcmp(s, "\t.zcall") != 0)
					return 0;	/* .zcall -: pushed before */
				break;
			}
			depth--;
		}
	}
	if(m < 0)
		return 0;
	for(m = k + 1, depth = 0; m < wl; m++) {
		const char *s = ol[a + m].s;

		if(startswith(s, "\t.zcallend")) {
			if(depth == 0)
				return 1;
			depth--;
		} else if(startswith(s, "\t.zcall"))
			depth++;
	}
	return 0;
}

/* the window at a: free, of one run, pushes and pops balanced in it, a
 * runtime routine's .byte operands with its call; for a tail routine,
 * ending the way out */
static int
winok(int a)
{
	int k, d;

	if(a + wl > nol)
		return 0;
	if(startswith(ol[a].s, "\t.byte") ||
	   (a + wl < nol && startswith(ol[a + wl].s, "\t.byte")))
		return 0;
	if(tail) {
		if(ol[a].trun < 0 || !ol[a + wl - 1].tend || ol[a + wl - 1].used)
			return 0;
		for(k = 0; k < wl - 1; k++)
			if(!ol[a + k].tok || ol[a + k].used || ol[a + k].trun != ol[a].trun)
				return 0;
		return 1;
	}
	if(ol[a].run < 0)
		return 0;
	for(k = 0, d = 0; k < wl; k++) {
		if(!ol[a + k].ok || ol[a + k].used || ol[a + k].run != ol[a].run)
			return 0;
		if(ol[a + k].ok == 2 && !insequence(a, k))
			return 0;
		if(pushline(ol[a + k].s))
			d++;
		else if(popline(ol[a + k].s) && --d < 0)
			return 0;
	}
	return d == 0;
}

typedef struct {
	int first;		/* a copy's first line */
	int len;
	int tail;		/* reached by JP, ends the way out */
} Routine;

static Routine *rt;
static int nrt, caprt;

static void
findall(void)
{
	Win *w;
	int nw, i, j, k, n, bytes, *occ;

	w = malloc((nol + 1) * sizeof *w);
	occ = malloc((nol + 1) * sizeof *occ);
	if(w == nil || occ == nil)
		abort();
	for(tail = 1; tail >= 0; tail--)
	for(wl = MaxRun; wl >= 2; wl--) {
		nw = 0;
		for(i = 0; i + wl <= nol; i++) {
			unsigned h = 0;

			if(!winok(i))
				continue;
			for(k = 0; k < wl; k++)
				h = h * 1000003u + (unsigned)ol[i + k].id;
			w[nw].at = i;
			w[nw].h = h;
			nw++;
		}
		qsort(w, nw, sizeof *w, wincmp);
		for(i = 0; i < nw; i = j) {
			for(j = i + 1; j < nw && w[j].h == w[i].h; j++)
				;
			/* one group of equal hashes: the copies of its first
			 * window still free, in order */
			for(bytes = 0, k = 0; k < wl; k++)
				bytes += ol[w[i].at + k].size;
			n = 0;
			for(k = i; k < j; k++)
				if(sameseq(w[i].at, w[k].at) && winok(w[k].at) &&
				   (n == 0 || w[k].at >= occ[n - 1] + wl))
					occ[n++] = w[k].at;
			if(n < 2 || n * bytes - (n * 3 + bytes + !tail) < MinGain)
				continue;
			if(nrt == caprt) {
				caprt = caprt ? 2 * caprt : 64;
				rt = realloc(rt, caprt * sizeof *rt);
				if(rt == nil)
					abort();
			}
			rt[nrt].first = occ[0];
			rt[nrt].len = wl;
			rt[nrt].tail = tail;
			for(k = 0; k < n; k++) {
				int m;

				for(m = 0; m < wl; m++)
					ol[occ[k] + m].used = 1;
				ol[occ[k]].call = nrt + 1;
			}
			nrt++;
		}
	}
	free(w);
	free(occ);
}

static long outlined;	/* routines of the unit so far: their names */

/*
 * text[0..len) the unit's functions; *cap its buffer's size: the routines
 * go at the end, and the text may move (realloc); spf: the frames are SP's.
 * Returns the new length.
 */
long
zsel_outline(char **text, long len, long *cap, int spf)
{
	long i, e, out, need, loc;
	int k, opaque, run, trun, base;
	char *t, *buf;

	t = *text;
	spframe = spf;
	nol = 0;
	ol = malloc(sizeof *ol * (size_t)(len / 2 + 2));
	if(ol == nil)
		abort();
	loc = 0;
	for(i = 0; i < len; i = e + 1) {
		for(e = i; e < len && t[e] != '\n'; e++)
			;
		if(e - i > 6 && strncmp(t + i, "\t.loc ", 6) == 0) {
			loc = strtol(t + i + 6, nil, 10);
			continue;
		}
		ol[nol].s = malloc((size_t)(e - i + 1));
		if(ol[nol].s == nil)
			abort();
		memcpy(ol[nol].s, t + i, (size_t)(e - i));
		ol[nol].s[e - i] = 0;
		ol[nol].loc = loc;
		loc = 0;
		nol++;
	}
	capid = 1;
	while(capid < 2 * nol + 2)
		capid *= 2;
	idtab = calloc((size_t)capid, sizeof *idtab);
	if(idtab == nil)
		abort();
	nidtab = 0;
	opaque = 0;
	run = -1;
	trun = -1;
	for(k = 0; k < nol; k++) {
		const char *s = ol[k].s;

		if(startswith(s, "\t.relax off"))
			opaque = 1;
		else if(startswith(s, "\t.relax on"))
			opaque = 0;
		ol[k].id = lineid(s);
		ol[k].size = mark(s) ? 0 : isize(s);
		ol[k].ok = opaque ? 0 : mark(s) ? 1 : outlinable(s, k + 1 < nol ? ol[k + 1].s : nil);
		if(!opaque && startswith(s, "\t.byte") && k > 0 && ol[k - 1].ok)
			ol[k].ok = 1;
		ol[k].tok = !opaque && tailable(s);
		ol[k].tend = !opaque && tailend(s);
		ol[k].used = 0;
		ol[k].call = 0;
		if(!ol[k].ok)
			run = -1;
		else if(run < 0)
			run = k;
		ol[k].run = ol[k].ok ? run : -1;
		if(!ol[k].tok)
			trun = -1;
		else if(trun < 0)
			trun = k;
		/* a tail's end belongs to the run before it */
		ol[k].trun = ol[k].tok ? trun : ol[k].tend && k > 0 ? ol[k - 1].trun : -1;
		if(!ol[k].tok)
			trun = -1;
	}
	nrt = 0;
	findall();
	if(nrt == 0)
		goto done;
	/* the copies made calls, the routines after the functions */
	base = (int)outlined;
	need = len + 1;
	for(k = 0; k < nrt; k++) {
		int m;

		need += 32;
		for(m = 0; m < rt[k].len; m++)
			need += (long)strlen(ol[rt[k].first + m].s) + 1;
	}
	buf = malloc((size_t)need + 64);
	if(buf == nil)
		abort();
	/* each source line before the first line (or call) from it on; the
	 * lines of a copy that start one, after its call; the routines none */
	out = 0;
	loc = 0;
	for(k = 0; k < nol; ) {
		if(ol[k].loc != 0)
			loc = ol[k].loc;
		if(loc != 0)
			out += sprintf(buf + out, "\t.loc %ld\n", loc);
		loc = 0;
		if(ol[k].call) {
			int m, n;

			n = rt[ol[k].call - 1].len;
			out += sprintf(buf + out, "\t%s __z80_O%d\n", rt[ol[k].call - 1].tail ? "jp" : "call",
				base + ol[k].call);
			for(m = 1; m < n; m++)
				if(ol[k + m].loc != 0)
					loc = ol[k + m].loc;
			k += n;
			continue;
		}
		out += sprintf(buf + out, "%s\n", ol[k].s);
		k++;
	}
	out += sprintf(buf + out, ".text\n");
	for(k = 0; k < nrt; k++) {
		int m;

		out += sprintf(buf + out, "__z80_O%d:\n", base + k + 1);
		for(m = 0; m < rt[k].len; m++) {
			const char *l = ol[rt[k].first + m].s;

			/* a routine that ends in a CALL and its own RET: a JP
			 * there, and the routine called returns for both */
			if(!rt[k].tail && m == rt[k].len - 1 && startswith(l, "\tcall ") &&
			   strchr(l, ',') == nil)
				out += sprintf(buf + out, "\tjp %s\n", l + 6);
			else
				out += sprintf(buf + out, "%s\n", l);
		}
		if(!rt[k].tail && !(rt[k].len > 0 &&
		   startswith(ol[rt[k].first + rt[k].len - 1].s, "\tcall ") &&
		   strchr(ol[rt[k].first + rt[k].len - 1].s, ',') == nil))
			out += sprintf(buf + out, "\tret\n");
	}
	outlined += nrt;
	if(out + 1 > *cap) {
		*cap = out + 1;
		*text = realloc(*text, (size_t)*cap);
		if(*text == nil)
			abort();
	}
	memcpy(*text, buf, (size_t)out);
	len = out;
	free(buf);
done:
	for(k = 0; k < nol; k++)
		free(ol[k].s);
	free(ol);
	free(idtab);
	return len;
}

/*
 * After the last round: a routine that is nothing but a JP to another one
 * (its whole body became that one, in a later round) is the other one's
 * name. Its callers go there and the routine is dropped. The text is
 * changed in place; the new length.
 */
long
zsel_outline_alias(char **textp, long len, long *cap)
{
	enum { MaxAlias = 4096 };
	static int to[MaxAlias];
	char *text = *textp, *buf;
	long r, e, w, q;
	int a, b, n, any, hops;
	char name[40];

	for(a = 0; a < MaxAlias; a++)
		to[a] = 0;
	any = 0;
	for(r = 0; r < len; r = e + 1) {
		long r2, e2;

		for(e = r; e < len && text[e] != '\n'; e++)
			;
		if(e - r < 9 || text[e - 1] != ':' || strncmp(text + r, "__z80_O", 7) != 0)
			continue;
		a = atoi(text + r + 7);
		r2 = e + 1;
		for(e2 = r2; e2 < len && text[e2] != '\n'; e2++)
			;
		if(e2 - r2 > 12 && strncmp(text + r2, "\tjp __z80_O", 11) == 0) {
			b = atoi(text + r2 + 11);
			n = snprintf(name, sizeof name, "\tjp __z80_O%d", b);
			if(a > 0 && a < MaxAlias && b > 0 && b < MaxAlias && a != b && n == e2 - r2) {
				to[a] = b;
				any = 1;
			}
		}
	}
	if(!any)
		return len;
	/* a name may get longer by a digit or two: room for it */
	buf = malloc((size_t)len + (size_t)len / 4 + 64);
	if(buf == nil)
		abort();
	w = 0;
	for(r = 0; r < len; r = e + 1) {
		for(e = r; e < len && text[e] != '\n'; e++)
			;
		/* the routine itself: its label and its one line go */
		if(e - r >= 9 && text[e - 1] == ':' && strncmp(text + r, "__z80_O", 7) == 0 &&
		   (a = atoi(text + r + 7)) > 0 && a < MaxAlias && to[a] != 0) {
			for(e = e + 1; e < len && text[e] != '\n'; e++)
				;
			continue;
		}
		/* any line that ends in the name of a routine: a call or a
		 * jump, with a condition or not */
		for(q = e; q > r && isdigit((uchar)text[q - 1]); q--)
			;
		if(q < e && e - q < 8 && q - r > 8 && text[r] == '\t' &&
		   strncmp(text + q - 7, "__z80_O", 7) == 0) {
			memcpy(name, text + q, (size_t)(e - q));
			name[e - q] = '\0';
			a = atoi(name);
			if(a > 0 && a < MaxAlias && to[a] != 0) {
				for(hops = 0; to[a] != 0 && hops < MaxAlias; hops++)
					a = to[a];
				memcpy(buf + w, text + r, (size_t)(q - r));
				w += q - r;
				w += sprintf(buf + w, "%d\n", a);
				continue;
			}
		}
		memcpy(buf + w, text + r, (size_t)(e - r));
		w += e - r;
		if(e < len)
			buf[w++] = '\n';
	}
	if(w + 1 > *cap) {
		*cap = w + 1;
		*textp = realloc(*textp, (size_t)*cap);
		if(*textp == nil)
			abort();
	}
	memcpy(*textp, buf, (size_t)w);
	free(buf);
	return w;
}
