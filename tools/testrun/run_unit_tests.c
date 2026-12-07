/* Multi-unit programs: tests/multi-unit/<case>/ holds several .l files that
 * form one program and expected.out. Each case is built both ways and
 * must print exactly expected.out:
 *   - C route: alefc -o <unit>.c for every unit, then one cc link
 *     against libalefstd and libalefrt;
 *   - native: alefc -6 -o prog with every unit on one command line.
 *
 * Usage: run_unit_tests <alefc> <alefinc> <compat-inc> <libalefstd.a>
 *        <libalefrt.a> <units-dir>
 */
#include "util.h"
#include "tr_local.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { Maxunits = 16 };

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
	return strcmp(*(char *const*)a, *(char *const*)b);
}

/* The case's .l files, sorted: the link order must not depend on readdir. */
static int
units(const char *dir, char **out)
{
	DIR *d;
	struct dirent *e;
	int n;

	d = opendir(dir);
	if(d == NULL)
		return -1;
	n = 0;
	while((e = readdir(d)) != NULL && n < Maxunits)
		if(endswith(e->d_name, ".l"))
			out[n++] = strdup(e->d_name);
	closedir(d);
	qsort(out, (size_t)n, sizeof out[0], cmpstr);
	return n;
}

static int
check(const char *what, const char *name, char **av, const char *log,
	const char *bin, const char *got, const char *exp)
{
	char *rv[2];
	int rc;

	if(tr_run(av, &rc, log) != 0 || rc != 0){
		printf("FAIL (%s build): %s\n", what, name);
		return 1;
	}
	rv[0] = (char*)bin;
	rv[1] = NULL;
	rc = -1;
	tr_run_timeout(rv, &rc, got, 30);
	if(rc != 0 || !tr_file_bytes_equal(got, exp)){
		printf("FAIL (%s run, exit %d): %s\n", what, rc, name);
		return 1;
	}
	return 0;
}

int
main(int argc, char **argv)
{
	const char *alefc, *alefinc, *compat, *libstd, *librt, *root;
	char work[TR_MaxPath], dir[TR_MaxPath], exp[TR_MaxPath], log[TR_MaxPath];
	char bin[TR_MaxPath], got[TR_MaxPath], src[TR_MaxPath], inc[TR_MaxPath];
	char *u[Maxunits], *cs[Maxunits], *av[Maxunits + 16];
	DIR *d;
	struct dirent *e;
	int status, total, n, i, k, rc, bad;

	if(argc < 7){
		fprintf(stderr, "usage: %s <alefc> <alefinc> <compat-inc> <libalefstd.a> "
			"<libalefrt.a> <units-dir>\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefinc = argv[2];
	compat = argv[3];
	libstd = argv[4];
	librt = argv[5];
	root = argv[6];
	if(tr_setenv("ALEFINC", alefinc) != 0 || tr_mkdtemp(work, sizeof work, "/tmp/alef-units") != 0)
		return 2;
	d = opendir(root);
	if(d == NULL){
		tr_rmtree(work);
		return 2;
	}
	status = 0;
	total = 0;
	while((e = readdir(d)) != NULL){
		if(e->d_name[0] == '.' || !tr_join3(dir, sizeof dir, root, "/", e->d_name)
		|| !tr_join(exp, sizeof exp, dir, "/expected.out") || !tr_isfile(exp))
			continue;
		total++;
		n = units(dir, u);
		if(n <= 0){
			printf("FAIL (no units): %s\n", e->d_name);
			status = 1;
			continue;
		}
		bad = 0;

		/* C route: one .c per unit, then one link */
		for(i = 0; i < n && !bad; i++){
			if(!tr_join3(src, sizeof src, dir, "/", u[i])
			|| !tr_join3(bin, sizeof bin, work, "/", u[i])
			|| !tr_join(bin, sizeof bin, bin, ".c")
			|| !tr_join3(log, sizeof log, work, "/", "c.log")){
				bad = 1;
				break;
			}
			cs[i] = strdup(bin);
			k = 0;
			av[k++] = (char*)alefc;
			av[k++] = "-o";
			av[k++] = cs[i];
			av[k++] = src;
			av[k] = NULL;
			if(tr_run(av, &rc, log) != 0 || rc != 0){
				printf("FAIL (C compile %s): %s\n", u[i], e->d_name);
				bad = 1;
			}
		}
		if(!bad){
			tr_join3(bin, sizeof bin, work, "/", "prog-c");
			tr_join3(got, sizeof got, work, "/", "got");
			tr_join(inc, sizeof inc, "-I", compat);
			k = 0;
			av[k++] = "cc";
			av[k++] = "-std=c99";
			av[k++] = "-pthread";
			av[k++] = "-w";
			av[k++] = inc;
			for(i = 0; i < n; i++)
				av[k++] = cs[i];
			av[k++] = (char*)libstd;
			av[k++] = (char*)librt;
			av[k++] = "-o";
			av[k++] = bin;
			av[k] = NULL;
			bad = check("C", e->d_name, av, log, bin, got, exp);
		}

		/* native: every unit on one command line */
		if(!bad){
			tr_join3(bin, sizeof bin, work, "/", "prog-6");
			k = 0;
			av[k++] = (char*)alefc;
			av[k++] = "-6";
			av[k++] = "-o";
			av[k++] = bin;
			for(i = 0; i < n; i++){
				tr_join3(src, sizeof src, dir, "/", u[i]);
				av[k++] = strdup(src);
			}
			av[k] = NULL;
			bad = check("native", e->d_name, av, log, bin, got, exp);
		}
		if(bad)
			status = 1;
		else
			printf("ok: %s\n", e->d_name);
	}
	closedir(d);
	tr_rmtree(work);
	printf("%d multi-unit programs checked\n", total);
	return status;
}
