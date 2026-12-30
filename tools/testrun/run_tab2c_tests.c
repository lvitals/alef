/* tab2c on small tables: every tests/tab2c/bad/<name>.tab must be refused
 * with the diagnostic of its first line, `; expect: <line>: <text>`, and
 * leave no output; every tests/tab2c/good/<name>.tab must be accepted.
 *
 * Usage: run_tab2c_tests <tab2c> <testdir>
 */
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char work[TR_MaxPath];

/* one table; bad: it must fail as its first line says */
static int
check(const char *tab2c, const char *path, const char *name, int bad)
{
	char out[TR_MaxPath], log[TR_MaxPath], msg[8192], text[8192], want[16384];
	char *av[8], *e;
	int rc;

	if(!tr_join(out, sizeof out, work, "/out.h") || !tr_join(log, sizeof log, work, "/log"))
		return 0;
	remove(out);
	av[0] = (char *)tab2c;
	av[1] = (char *)path;
	av[2] = "-o";
	av[3] = out;
	av[4] = "-p";
	av[5] = "t";
	av[6] = NULL;
	if(tr_run(av, &rc, log) != 0 || tr_readfile(log, msg, sizeof msg) < 0) {
		printf("FAIL: %s: cannot run %s\n", name, tab2c);
		return 0;
	}
	if(!bad) {
		if(rc == 0 && tr_isfile(out))
			return 1;
		printf("FAIL: %s refused: %s", name, msg);
		return 0;
	}
	if(tr_readfile(path, text, sizeof text) < 0 || strncmp(text, "; expect: ", 10) != 0) {
		printf("FAIL: %s: no `; expect: <line>: <text>` first line\n", name);
		return 0;
	}
	if((e = strchr(text, '\n')) != NULL)
		*e = 0;
	snprintf(want, sizeof want, "%s:%s", name, text + 10);
	if(rc != 1) {
		printf("FAIL: %s: exit %d, not refused\n", name, rc);
		return 0;
	}
	if(!tr_contains(msg, want)) {
		printf("FAIL: %s: expected \"%s\", got: %s", name, want, msg);
		return 0;
	}
	if(tr_isfile(out)) {
		printf("FAIL: %s: refused, but wrote its output\n", name);
		return 0;
	}
	return 1;
}

static int
checkdir(const char *tab2c, const char *dir, const char *sub, int bad, int *n)
{
	char base[TR_MaxPath], path[TR_MaxPath];
	struct dirent *e;
	size_t len;
	int ok = 1, seen = 0;
	DIR *d;

	if(!tr_join3(base, sizeof base, dir, "/", sub) || (d = opendir(base)) == NULL) {
		printf("FAIL: cannot open %s/%s\n", dir, sub);
		return 0;
	}
	while((e = readdir(d)) != NULL) {
		len = strlen(e->d_name);
		if(len < 5 || strcmp(e->d_name + len - 4, ".tab") != 0)
			continue;
		seen++;
		if(tr_join3(path, sizeof path, base, "/", e->d_name) &&
		   check(tab2c, path, e->d_name, bad))
			(*n)++;
		else
			ok = 0;
	}
	closedir(d);
	if(seen == 0) {
		printf("FAIL: no table in %s\n", base);
		return 0;
	}
	return ok;
}

int
main(int argc, char **argv)
{
	int ok, nbad = 0, ngood = 0;

	if(argc != 3) {
		fprintf(stderr, "usage: %s <tab2c> <testdir>\n", argv[0]);
		return 2;
	}
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-tab2c") != 0) {
		fprintf(stderr, "run_tab2c_tests: mkdtemp failed\n");
		return 2;
	}
	ok = checkdir(argv[1], argv[2], "bad", 1, &nbad);
	ok &= checkdir(argv[1], argv[2], "good", 0, &ngood);
	tr_rmtree(work);
	printf("tab2c: %d tables refused, %d accepted\n", nbad, ngood);
	return ok ? 0 : 1;
}
