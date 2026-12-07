/* Differential fuzzing of the two backends.
 *
 * For each seed, generate a random but well-defined Alef program,
 * build it through the C route (alefc -> cc) and the native one
 * (alefc -6), run both, and compare what they print. A difference, a
 * program that builds on one route and not the other, a crash or a
 * hang is a compiler bug. A failing program is minimised (statement
 * lines removed while the same kind of failure persists) and kept.
 *
 * "Well-defined" is what makes a difference mean a bug: arithmetic is
 * done on unsigned types (wrap-around is defined) and only converted
 * to signed ones; shift counts are masked below the width; divisors
 * are forced odd (never zero, never -1); loops have fixed bounds and
 * their counters are never assigned in the body; functions only call
 * the ones generated before them and have no side effects (calls in
 * one expression are unordered, so neither what they write nor the
 * order of their mix() calls may matter);
 * every variable is initialised before it is read. Each program ends by hashing every variable and printing
 * the hash.
 *
 * Usage: run_fuzz <alefc> <alefinc> <compat-inc> <libalefstd.a>
 *        <libalefrt.a> <out-dir> <first-seed> <count>
 */
#include "util.h"
#include "tr_local.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	Maxdepth	= 3,
	Nfunc		= 4,
	Maxlines	= 4096,
	Timeout		= 20,
};

/* xorshift64*: deterministic for a seed, the same on every host */
static unsigned long long rng;

static unsigned
rnd(unsigned n)
{
	rng ^= rng >> 12;
	rng ^= rng << 25;
	rng ^= rng >> 27;
	return (unsigned)((rng * 2685821657736338717ULL) >> 33) % n;
}

typedef struct {
	const char	*name;	/* Alef spelling */
	int		bits;
	int		issigned;
} Ty;

static Ty tys[] = {
	{"byte", 8, 0},
	{"sint", 16, 1},
	{"usint", 16, 0},
	{"int", 32, 1},
	{"uint", 32, 0},
	{"lint", 64, 1},
	{"ulint", 64, 0},
};
enum { Nty = sizeof tys / sizeof tys[0] };

static const char *ut32 = "uint", *ut64 = "ulint";

typedef struct {
	char	name[16];
	int	ty;
} Var;

/* the variables in scope while generating a function body */
static Var vars[64];
static int nvars;
static int navail;		/* vars[0..navail) hold a value and may be read */
static int loopdepth;
static int curfunc;		/* functions below this index may be called */
static int inmain;		/* only main writes st and arr (see stmt) */

static FILE *out;

static void
emit(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(out, fmt, ap);
	va_end(ap);
}

static void expr(int ty, int depth);

/* an unsigned expression of 32 or 64 bits, the working width */
static void
uexpr(int wide, int depth)
{
	const char *u;
	int k;

	u = wide ? ut64 : ut32;
	if(depth >= Maxdepth || rnd(4) == 0) {
		k = rnd(5);
		if(k == 0 || navail == 0) {
			static const char *consts[] = {
				"0", "1", "2", "3", "7", "255", "256", "65535",
				"0x7fffffff", "0x80000000", "0xffffffff", "12345",
				"0xdeadbeef",
			};
			emit("((%s)%s)", u, consts[rnd(sizeof consts / sizeof consts[0])]);
		} else if(k == 1 && wide)
			emit("((%s)0x123456789abcdef)", u);
		else
			emit("((%s)%s)", u, vars[rnd(navail)].name);
		return;
	}
	switch(rnd(13)) {
	case 0: emit("("); uexpr(wide, depth+1); emit(" + "); uexpr(wide, depth+1); emit(")"); break;
	case 1: emit("("); uexpr(wide, depth+1); emit(" - "); uexpr(wide, depth+1); emit(")"); break;
	case 2: emit("("); uexpr(wide, depth+1); emit(" * "); uexpr(wide, depth+1); emit(")"); break;
	case 3: emit("("); uexpr(wide, depth+1); emit(" & "); uexpr(wide, depth+1); emit(")"); break;
	case 4: emit("("); uexpr(wide, depth+1); emit(" | "); uexpr(wide, depth+1); emit(")"); break;
	case 5: emit("("); uexpr(wide, depth+1); emit(" ^ "); uexpr(wide, depth+1); emit(")"); break;
	case 6:
		emit("("); uexpr(wide, depth+1); emit(" << ("); uexpr(0, depth+1);
		emit(" & %d))", wide ? 63 : 31);
		break;
	case 7:
		emit("("); uexpr(wide, depth+1); emit(" >> ("); uexpr(0, depth+1);
		emit(" & %d))", wide ? 63 : 31);
		break;
	case 8: emit("("); uexpr(wide, depth+1); emit(" / ("); uexpr(wide, depth+1); emit(" | 1))"); break;
	case 9: emit("("); uexpr(wide, depth+1); emit(" %% ("); uexpr(wide, depth+1); emit(" | 1))"); break;
	case 10: emit("(~"); uexpr(wide, depth+1); emit(")"); break;
	case 11:	/* a comparison or logical op, 0 or 1 */
		{
			static const char *ops[] = {"==", "!=", "<", ">", "<=", ">=", "&&", "||"};
			emit("((%s)(", u); uexpr(wide, depth+1);
			emit(" %s ", ops[rnd(8)]); uexpr(wide, depth+1); emit("))");
		}
		break;
	case 12:	/* a signed comparison, through converted operands */
		k = 3 + 2*(int)rnd(2);		/* int or lint */
		emit("((%s)(", u); expr(k, depth+1);
		emit(" %s ", rnd(2) ? "<" : ">="); expr(k, depth+1); emit("))");
		break;
	}
	if(curfunc > 0 && depth < Maxdepth - 1 && rnd(8) == 0) {
		emit(" + (%s)f%d(", u, rnd(curfunc));
		uexpr(0, depth+1); emit(", "); uexpr(0, depth+1); emit(")");
	}
}

/* an expression of type tys[ty]: working-width unsigned, converted */
static void
expr(int ty, int depth)
{
	emit("((%s)", tys[ty].name);
	uexpr(tys[ty].bits == 64, depth);
	emit(")");
}

static int
pickvar(void)
{
	return nvars ? (int)rnd(nvars) : -1;
}

static void stmt(int depth);

/*
 * Fold a value into the result. main hashes it (mix() updates h). An
 * f_k has no side effect at all - it may be called several times in
 * one expression of main, in an unspecified order, and mix()'s hash
 * depends on the order - so it folds into one of its own variables,
 * which reaches main through its return value.
 */
static void
sink(int v)
{
	if(inmain) {
		emit("mix((ulint)"); uexpr(1, 1); emit(");\n");
		return;
	}
	emit("%s = (%s)(%s ^ ", vars[v].name, tys[vars[v].ty].name, vars[v].name);
	expr(vars[v].ty, 1);
	emit(");\n");
}

static void
block(int depth, int n)
{
	int i;

	emit("{\n");
	for(i = 0; i < n; i++)
		stmt(depth + 1);
	emit("}\n");
}

static void
stmt(int depth)
{
	int v, k;

	v = pickvar();
	k = rnd(depth > 2 ? 4 : 9);
	if(v < 0)
		k = 8;
	switch(k) {
	case 0: case 1: case 2:
		emit("%s = ", vars[v].name); expr(vars[v].ty, 0); emit(";\n");
		break;
	case 3:
		if(tys[vars[v].ty].issigned) {	/* compound ops only where they wrap */
			emit("%s = ", vars[v].name); expr(vars[v].ty, 0); emit(";\n");
			break;
		}
		{
			static const char *ops[] = {"+=", "-=", "*=", "&=", "|=", "^="};
			emit("%s %s ", vars[v].name, ops[rnd(6)]); expr(vars[v].ty, 1); emit(";\n");
		}
		break;
	case 4:
		emit("if(("); uexpr(0, 1); emit(") & 1)\n"); block(depth, 1 + rnd(3));
		if(rnd(2)) { emit("else\n"); block(depth, 1 + rnd(2)); }
		break;
	case 5:
		if(loopdepth >= 2) {
			sink(v);
			break;
		}
		emit("for(i%d = 0; i%d < %d; i%d++)\n", loopdepth, loopdepth, 1 + rnd(6), loopdepth);
		loopdepth++;
		block(depth, 1 + rnd(3));
		loopdepth--;
		break;
	case 6:
		emit("switch((int)("); uexpr(0, 1); emit(" & 3)) {\n");
		for(k = 0; k < 3; k++) {
			emit("case %d:\n", k);
			stmt(depth + 1);
			if(rnd(3))
				emit("break;\n");
		}
		emit("default:\n"); stmt(depth + 1); emit("break;\n}\n");
		break;
	case 7:
		/*
		 * Only main: if an f_k wrote st or arr, then `st.b ^= arr[e]`
		 * with a call to it in e would read st.b before or after the
		 * call - unspecified, and the backends legitimately differ.
		 */
		if(!inmain) {
			sink(v);
			break;
		}
		emit("arr[("); uexpr(0, 1); emit(") & 7] = "); expr(4, 1); emit(";\n");
		emit("st.b ^= arr[("); uexpr(0, 1); emit(") & 7];\n");
		break;
	default:
		sink(v);
		break;
	}
}

static void
decls(int n, const char *prefix)
{
	int i;

	for(i = 0; i < n && nvars < 60; i++) {
		snprintf(vars[nvars].name, sizeof vars[nvars].name, "%s%d", prefix, i);
		vars[nvars].ty = (int)rnd(Nty);
		emit("\t%s %s;\n", tys[vars[nvars].ty].name, vars[nvars].name);
		nvars++;
	}
}

static void
inits(int from)
{
	int i;

	for(i = from; i < nvars; i++) {
		navail = i;	/* only what is already initialised */
		emit("\t%s = ", vars[i].name); expr(vars[i].ty, 1); emit(";\t/*init*/\n");
	}
	navail = nvars;
}

static void
hashall(int from)
{
	int i;

	for(i = from; i < nvars; i++)
		emit("\tmix((ulint)%s);\n", vars[i].name);
}

static void
genprog(unsigned long long seed, FILE *f)
{
	int i, n, first;

	rng = seed * 0x9E3779B97F4A7C15ULL + 1;
	out = f;
	inmain = 0;
	emit("/* fuzz seed %llu */\n#include <alef.h>\n\n", seed);
	emit("aggr S\n{\n\tint\ta;\n\tuint\tb;\n\tbyte\tc;\n\tulint\td;\n};\n\n");
	emit("ulint\th;\nuint\tarr[8];\nS\tst;\n");
	nvars = 0;
	emit("\nvoid\nmix(ulint v)\n{\n\th = (h ^ v) * 1099511628211;\n}\n");

	for(curfunc = 0; curfunc < Nfunc; curfunc++) {
		emit("\nuint\nf%d(uint p0, uint p1)\n{\n", curfunc);
		nvars = 0;
		strcpy(vars[0].name, "p0"); vars[0].ty = 4;
		strcpy(vars[1].name, "p1"); vars[1].ty = 4;
		nvars = 2;
		emit("\tint i0, i1;\n");
		first = nvars;
		decls(1 + rnd(4), "l");
		emit("\n");
		inits(first);
		n = 2 + rnd(6);
		for(i = 0; i < n; i++)
			stmt(1);
		emit("\treturn (uint)"); uexpr(0, 1); emit(";\n}\n");
	}

	inmain = 1;
	emit("\nvoid\nmain(void)\n{\n\tint i0, i1;\n");
	nvars = 0;
	decls(4 + rnd(8), "v");
	emit("\n\th = 14695981039346656037;\n");
	for(i = 0; i < 8; i++)
		emit("\tarr[%d] = %u;\n", i, rnd(100000));
	emit("\tst.a = 1;\n\tst.b = 2;\n\tst.c = 3;\n\tst.d = 4;\n");
	inits(0);
	n = 8 + rnd(16);
	for(i = 0; i < n; i++)
		stmt(1);
	hashall(0);
	for(i = 0; i < 8; i++)
		emit("\tmix((ulint)arr[%d]);\n", i);
	emit("\tmix((ulint)st.a);\n\tmix((ulint)st.b);\n\tmix((ulint)st.c);\n\tmix(st.d);\n");
	emit("\tprint(\"%%x %%x\\n\", (uint)(h >> 32), (uint)h);\n}\n");
}

/* ---- building and running ---- */

static const char *alefc, *compat, *libstd, *librt, *outdir;
static char work[TR_MaxPath];

enum { Ok, Cfail, Nfail, Crun, Nrun, Differ };
static const char *kinds[] = {
	"ok", "C route does not build", "native does not build",
	"C binary fails", "native binary fails", "outputs differ",
};

static int
runfile(const char *src, char *cout, size_t ccap, char *nout, size_t ncap)
{
	char csrc[TR_MaxPath], cbin[TR_MaxPath], nbin[TR_MaxPath], log[TR_MaxPath];
	char got[TR_MaxPath], inc[TR_MaxPath];
	char *av[16];
	int rc, cok, nok;
	FILE *f;
	size_t n;

	tr_join3(csrc, sizeof csrc, work, "/", "p.c");
	tr_join3(cbin, sizeof cbin, work, "/", "pc");
	tr_join3(nbin, sizeof nbin, work, "/", "pn");
	tr_join3(log, sizeof log, work, "/", "log");
	tr_join3(got, sizeof got, work, "/", "got");
	tr_join(inc, sizeof inc, "-I", compat);
	remove(cbin);
	remove(nbin);

	av[0] = (char*)alefc; av[1] = "-o"; av[2] = csrc; av[3] = (char*)src; av[4] = NULL;
	cok = tr_run(av, &rc, log) == 0 && rc == 0;
	if(cok) {
		av[0] = "cc"; av[1] = "-std=c99"; av[2] = "-w"; av[3] = "-pthread";
		av[4] = inc; av[5] = csrc; av[6] = (char*)libstd; av[7] = (char*)librt;
		av[8] = "-o"; av[9] = cbin; av[10] = NULL;
		cok = tr_run(av, &rc, log) == 0 && rc == 0;
	}
	av[0] = (char*)alefc; av[1] = "-6"; av[2] = "-o"; av[3] = nbin; av[4] = (char*)src; av[5] = NULL;
	nok = tr_run(av, &rc, log) == 0 && rc == 0;
	if(!cok && !nok)
		return Cfail;	/* the generator's fault if both refuse it */
	if(!cok)
		return Cfail;
	if(!nok)
		return Nfail;

	cout[0] = nout[0] = 0;
	av[0] = cbin; av[1] = NULL;
	rc = -1;
	tr_run_timeout(av, &rc, got, Timeout);
	if(rc != 0)
		return Crun;
	f = fopen(got, "r");
	n = f ? fread(cout, 1, ccap - 1, f) : 0;
	cout[n] = 0;
	if(f)
		fclose(f);
	av[0] = nbin;
	rc = -1;
	tr_run_timeout(av, &rc, got, Timeout);
	if(rc != 0)
		return Nrun;
	f = fopen(got, "r");
	n = f ? fread(nout, 1, ncap - 1, f) : 0;
	nout[n] = 0;
	if(f)
		fclose(f);
	return strcmp(cout, nout) == 0 ? Ok : Differ;
}

static char *lines[Maxlines];
static int nlines;

static void
readlines(const char *path)
{
	FILE *f;
	char buf[8192];

	nlines = 0;
	f = fopen(path, "r");
	if(f == NULL)
		return;
	while(nlines < Maxlines && fgets(buf, sizeof buf, f) != NULL)
		lines[nlines++] = strdup(buf);
	fclose(f);
}

static void
writelines(const char *path, int skip)
{
	FILE *f;
	int i;

	f = fopen(path, "w");
	for(i = 0; i < nlines; i++)
		if(i != skip && lines[i] != NULL)
			fputs(lines[i], f);
	fclose(f);
}

/* A simple statement line: removable without breaking the syntax. */
static int
removable(const char *l)
{
	size_t n;

	while(*l == '\t' || *l == ' ')
		l++;
	n = strlen(l);
	if(n < 2 || strchr(l, ';') == NULL)
		return 0;
	if(!strncmp(l, "return", 6) || !strncmp(l, "break", 5) || !strncmp(l, "print", 5))
		return 0;
	if(!strncmp(l, "int ", 4) || strchr(l, '{') || strchr(l, '}'))
		return 0;
	if(strstr(l, "/*init*/") != NULL)	/* removing it reads garbage */
		return 0;
	/* declarations: "<type> name;" */
	return strchr(l, '=') != NULL || !strncmp(l, "mix(", 4) || strstr(l, "=") != NULL;
}

/* Drop statement lines one at a time while the failure stays the same kind. */
static void
minimise(const char *path, int kind)
{
	char tmp[TR_MaxPath], a[4096], b[4096];
	int i, changed;
	char *saved;

	tr_join3(tmp, sizeof tmp, work, "/", "min.l");
	readlines(path);
	do {
		changed = 0;
		for(i = 0; i < nlines; i++) {
			if(lines[i] == NULL || !removable(lines[i]))
				continue;
			writelines(tmp, i);
			if(runfile(tmp, a, sizeof a, b, sizeof b) == kind) {
				saved = lines[i];
				lines[i] = NULL;
				free(saved);
				changed = 1;
			}
		}
	} while(changed);
	writelines(path, -1);
}

int
main(int argc, char **argv)
{
	const char *alefinc;
	char src[TR_MaxPath], keep[TR_MaxPath], name[64], a[4096], b[4096];
	unsigned long long seed, first, count;
	int kind, bad, gen;
	FILE *f;

	if(argc == 3 && !strcmp(argv[1], "-g")) {	/* print one seed's program */
		genprog(strtoull(argv[2], NULL, 10), stdout);
		return 0;
	}
	if(argc < 9) {
		fprintf(stderr, "usage: %s <alefc> <alefinc> <compat-inc> <libalefstd.a> "
			"<libalefrt.a> <out-dir> <first-seed> <count>\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefinc = argv[2];
	compat = argv[3];
	libstd = argv[4];
	librt = argv[5];
	outdir = argv[6];
	first = strtoull(argv[7], NULL, 10);
	count = strtoull(argv[8], NULL, 10);
	if(tr_setenv("ALEFINC", alefinc) != 0 || tr_mkdtemp(work, sizeof work, "/tmp/alef-fuzz") != 0)
		return 2;
	tr_join3(src, sizeof src, work, "/", "p.l");
	bad = 0;
	gen = 0;
	for(seed = first; seed < first + count; seed++) {
		f = fopen(src, "w");
		if(f == NULL)
			return 2;
		genprog(seed, f);
		fclose(f);
		kind = runfile(src, a, sizeof a, b, sizeof b);
		if(kind == Cfail) {
			/* the C route refusing a program is either a generator
			 * slip or a front-end bug: keep it, but separately */
			gen++;
		}
		if(kind == Ok)
			continue;
		bad++;
		snprintf(name, sizeof name, "/fail-%llu.l", seed);
		tr_join(keep, sizeof keep, outdir, name);
		f = fopen(keep, "w");
		if(f != NULL) {
			FILE *g = fopen(src, "r");
			int c;

			while(g != NULL && (c = fgetc(g)) != EOF)
				fputc(c, f);
			if(g != NULL)
				fclose(g);
			fclose(f);
			minimise(keep, kind);
		}
		printf("FAIL seed %llu: %s -> %s\n", seed, kinds[kind], keep);
		if(kind == Differ)
			printf("    C:      %s    native: %s", a, b);
		fflush(stdout);
	}
	tr_rmtree(work);
	printf("%llu programs, %d failing (%d refused by the C route)\n", count, bad, gen);
	return bad != 0;
}
