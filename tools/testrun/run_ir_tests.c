/* AST -> Alef IR lowering checks (alefc -d R).
 *
 * 1. Golden: every tests/ir/<name>.{c,l} lowers to exactly
 *    tests/ir/<name>.ir.  A name containing ".z80." compiles for z80-cpm,
 *    so the 16-bit data model is covered too.
 * 2. Sweep: every source under tests/native, tests/c99 and samples lowers,
 *    with no fallback, verifier failure or crash.
 * 3. ABI: tests/ir/{abi,abi-wide}/{callee,caller}.c with each side built
 *    through the IR or by the host C compiler (an independent System V
 *    implementation), linked by alefc and run against `expected` (from gcc).
 *
 * Usage: run_ir_tests <alefc> <alefinc> [<cc>]
 */
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

enum { MaxOut = 1 << 20 };

static char out[MaxOut];
static char want[MaxOut];
static const char *alefc;
static const char *hostcc;
static char tmp[TR_MaxPath];

static int
endswith(const char *s, const char *suf)
{
	size_t ns, nf;

	ns = strlen(s);
	nf = strlen(suf);
	return ns >= nf && !strcmp(s + ns - nf, suf);
}

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* Sorted list of dir entries ending in one of the suffixes. */
static int
listdir(const char *dir, const char *suf1, const char *suf2, char ***names)
{
	DIR *d;
	struct dirent *e;
	char **v;
	int n, cap;

	*names = NULL;
	d = opendir(dir);
	if(d == NULL)
		return -1;
	v = NULL;
	n = cap = 0;
	while((e = readdir(d)) != NULL) {
		if(!endswith(e->d_name, suf1) && (suf2 == NULL || !endswith(e->d_name, suf2)))
			continue;
		if(n == cap) {
			cap = cap ? cap * 2 : 64;
			v = realloc(v, (size_t)cap * sizeof v[0]);
			if(v == NULL)
				exit(2);
		}
		v[n++] = strdup(e->d_name);
	}
	closedir(d);
	qsort(v, (size_t)n, sizeof v[0], cmpstr);
	*names = v;
	return n;
}

/* Lower src; output lands in `out`.  Returns the wait status. */
static int
lower(const char *src, int z80)
{
	char obj[TR_MaxPath], log[TR_MaxPath];
	char *av[10];
	int ac, st;

	if(!tr_join(obj, sizeof obj, tmp, "/x.o") || !tr_join(log, sizeof log, tmp, "/out.txt"))
		exit(2);
	ac = 0;
	av[ac++] = (char *)alefc;
	if(z80)
		av[ac++] = "--target=z80-cpm";
	av[ac++] = "-w";
	av[ac++] = "-d";
	av[ac++] = "R";
	av[ac++] = "-c";
	av[ac++] = "-o";
	av[ac++] = obj;
	av[ac++] = (char *)src;
	av[ac] = NULL;
	if(tr_run_timeout(av, &st, log, 120) != 0)
		return -1;
	if(tr_readfile(log, out, sizeof out) < 0)
		out[0] = 0;
	return st;
}

/* The IR dump and summary lines, without unrelated diagnostics. */
static void
irlines(char *s)
{
	char *r, *w, *nl;
	int keep, infunc;

	r = w = s;
	infunc = 0;
	while(*r) {
		nl = strchr(r, '\n');
		if(nl == NULL)
			nl = r + strlen(r);
		keep = infunc || !strncmp(r, "func ", 5) || !strncmp(r, "ir: ", 4);
		if(!strncmp(r, "func ", 5))
			infunc = nl[-1] == '{';
		else if(infunc && r[0] == '}')
			infunc = 0;
		if(keep) {
			memmove(w, r, (size_t)(nl - r));
			w += nl - r;
			*w++ = '\n';
		}
		r = *nl ? nl + 1 : nl;
	}
	*w = 0;
}

static int
golden(void)
{
	char **names, src[TR_MaxPath], exp[TR_MaxPath];
	int n, i, bad, st;
	size_t len;

	n = listdir("tests/ir", ".c", ".l", &names);
	if(n <= 0) {
		fprintf(stderr, "run_ir_tests: no sources in tests/ir\n");
		return 1;
	}
	bad = 0;
	for(i = 0; i < n; i++) {
		if(!tr_join3(src, sizeof src, "tests/ir", "/", names[i]))
			exit(2);
		strcpy(exp, src);
		len = strlen(exp);
		strcpy(exp + len - 2, ".ir");
		st = lower(src, strstr(names[i], ".z80.") != NULL);
		irlines(out);
		if(st != 0 || tr_readfile(exp, want, sizeof want) < 0 || strcmp(out, want) != 0) {
			fprintf(stderr, "FAIL: ir golden %s (status %d)\n--- got\n%s--- want %s\n",
				names[i], st, out, exp);
			bad++;
		} else
			printf("ok: ir golden %s\n", names[i]);
		free(names[i]);
	}
	free(names);
	printf("%d/%d IR golden tests checked\n", n - bad, n);
	return bad != 0;
}

static int
sweepdir(const char *dir, const char *suf, int *files, long *lowered, long *fellback)
{
	char **names, src[TR_MaxPath], *p;
	int n, i, bad, st;
	long l, f;

	n = listdir(dir, suf, NULL, &names);
	if(n < 0) {
		fprintf(stderr, "run_ir_tests: cannot open %s\n", dir);
		return 1;
	}
	bad = 0;
	for(i = 0; i < n; i++) {
		if(!tr_join3(src, sizeof src, dir, "/", names[i]))
			exit(2);
		st = lower(src, 0);
		if(st < 0 || st == 124 || WIFSIGNALED(st) || strstr(out, "fails verification") != NULL) {
			fprintf(stderr, "FAIL: ir sweep %s (status %d)\n%s", src, st, out);
			bad++;
		}
		for(p = out; (p = strstr(p, "ir: ")) != NULL; p += 4)
			if(sscanf(p, "ir: %ld lowered, %ld fell back", &l, &f) == 2) {
				*lowered += l;
				*fellback += f;
			}
		(*files)++;
		free(names[i]);
	}
	free(names);
	return bad;
}

/* src -o obj, by alefc through the IR or, when `cc`, by the host compiler. */
static int
compileobj(const char *src, const char *obj, int cc)
{
	char *av[12], log[TR_MaxPath];
	int ac, st;

	if(!tr_join(log, sizeof log, tmp, "/abi.log"))
		exit(2);
	ac = 0;
	if(cc) {
		av[ac++] = (char *)hostcc;
		av[ac++] = "-O1";
	} else {
		av[ac++] = (char *)alefc;
		av[ac++] = "-w";
	}
	av[ac++] = "-c";
	av[ac++] = "-o";
	av[ac++] = (char *)obj;
	av[ac++] = (char *)src;
	av[ac] = NULL;
	if(tr_run_timeout(av, &st, log, 120) != 0 || st != 0) {
		tr_readfile(log, out, sizeof out);
		fprintf(stderr, "%s", out);
		return 0;
	}
	return 1;
}

static int
abicase(const char *dir, int callee_cc, int caller_cc)
{
	char src[TR_MaxPath], ce[TR_MaxPath], cr[TR_MaxPath], exe[TR_MaxPath], log[TR_MaxPath];
	char *av[8];
	int st;

	if(!tr_join(ce, sizeof ce, tmp, "/ce.o") || !tr_join(cr, sizeof cr, tmp, "/cr.o") ||
	   !tr_join(exe, sizeof exe, tmp, "/abi") || !tr_join(log, sizeof log, tmp, "/abi.out"))
		exit(2);
	out[0] = 0;
	if(!tr_join3(src, sizeof src, dir, "/", "callee.c") || !compileobj(src, ce, callee_cc))
		return 0;
	if(!tr_join3(src, sizeof src, dir, "/", "caller.c") || !compileobj(src, cr, caller_cc))
		return 0;
	av[0] = (char *)alefc;
	av[1] = "-o";
	av[2] = exe;
	av[3] = ce;
	av[4] = cr;
	av[5] = NULL;
	if(tr_run(av, &st, log) != 0 || st != 0)
		return 0;
	av[0] = exe;
	av[1] = NULL;
	if(tr_run_timeout(av, &st, log, 20) != 0 || st != 0)
		return 0;
	if(!tr_join3(src, sizeof src, dir, "/", "expected") ||
	   tr_readfile(src, want, sizeof want) < 0 || tr_readfile(log, out, sizeof out) < 0)
		return 0;
	return strcmp(out, want) == 0;
}

/* IR/IR, and each side against the host compiler when there is one. */
static int
abi(void)
{
	static const char *dirs[] = { "tests/ir/abi", "tests/ir/abi-wide" };
	static const char *names[] = { "IR", "CC" };
	int d, ce, cr, n, bad;

	n = bad = 0;
	for(d = 0; d < 2; d++)
		for(ce = 0; ce < 2; ce++)
			for(cr = 0; cr < 2; cr++) {
				if((ce && cr) || ((ce || cr) && hostcc == NULL))
					continue;
				n++;
				if(abicase(dirs[d], ce, cr))
					printf("ok: %s callee=%s caller=%s\n", dirs[d], names[ce], names[cr]);
				else {
					fprintf(stderr, "FAIL: %s callee=%s caller=%s\n%s", dirs[d],
						names[ce], names[cr], out);
					bad++;
				}
			}
	printf("%d/%d IR ABI interop cases checked\n", n - bad, n);
	return bad != 0;
}

int
main(int argc, char **argv)
{
	int bad, files;
	long lowered, fellback;

	if(argc != 3 && argc != 4) {
		fprintf(stderr, "usage: %s <alefc> <alefinc> [<cc>]\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	hostcc = argc == 4 ? argv[3] : NULL;
	tr_setenv("ALEFINC", argv[2]);
	if(tr_mkdtemp(tmp, sizeof tmp, "alef-ir") != 0) {
		fprintf(stderr, "run_ir_tests: cannot create a temporary directory\n");
		return 2;
	}
	bad = golden();
	bad |= abi();
	files = 0;
	lowered = fellback = 0;
	bad |= sweepdir("tests/native", ".l", &files, &lowered, &fellback) != 0;
	bad |= sweepdir("tests/c99", ".c", &files, &lowered, &fellback) != 0;
	bad |= sweepdir("samples", ".l", &files, &lowered, &fellback) != 0;
	printf("IR sweep: %d files, %ld functions lowered, %ld fell back\n",
		files, lowered, fellback);
	/* amd64 compiles everything through the IR: a fallback is a gap */
	if(fellback != 0) {
		fprintf(stderr, "FAIL: ir sweep: %ld functions did not lower\n", fellback);
		bad = 1;
	}
	tr_rmtree(tmp);
	return bad;
}
