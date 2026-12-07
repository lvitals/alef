/* Run the concurrency stress programs (tests/stress/, see its README):
 * each must exit 0 within the timeout and print exactly
 * expected/<name>.out. stdout and stderr are captured together, so a
 * ThreadSanitizer report (the tsan build sets halt_on_error) fails the
 * comparison too; the first lines of the output are shown on failure.
 *
 * Usage: run_stress_tests <builddir-with-binaries> <expected-dir> [timeout-sec]
 */
#include "util.h"
#include "tr_local.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { Showlines = 40 };

static int
endswith(const char *s, const char *suf)
{
	size_t ns, nf;

	ns = strlen(s);
	nf = strlen(suf);
	return ns >= nf && !strcmp(s + ns - nf, suf);
}

static void
show(const char *path)
{
	FILE *f;
	char line[1024];
	int n;

	f = fopen(path, "r");
	if(f == NULL)
		return;
	for(n = 0; n < Showlines && fgets(line, sizeof line, f) != NULL; n++)
		printf("    | %s", line);
	fclose(f);
}

int
main(int argc, char **argv)
{
	const char *builddir, *expdir;
	char work[TR_MaxPath], bin[TR_MaxPath], got[TR_MaxPath], exp[TR_MaxPath];
	char name[256];
	char *av[2];
	unsigned timeout;
	DIR *d;
	struct dirent *e;
	int status, total, ran, rc;
	size_t dn;

	if(argc < 3){
		fprintf(stderr, "usage: %s <builddir> <expected-dir> [timeout-sec]\n", argv[0]);
		return 2;
	}
	builddir = argv[1];
	expdir = argv[2];
	timeout = argc >= 4 ? (unsigned)atoi(argv[3]) : 120;
	if(timeout == 0)
		timeout = 120;
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-stress") != 0)
		return 2;
	d = opendir(expdir);
	if(d == NULL){
		tr_rmtree(work);
		return 2;
	}
	status = 0;
	total = 0;
	ran = 0;
	while((e = readdir(d)) != NULL){
		if(!endswith(e->d_name, ".out"))
			continue;
		total++;
		dn = strlen(e->d_name);
		if(dn - 4 >= sizeof name){
			status = 1;
			continue;
		}
		memcpy(name, e->d_name, dn - 4);
		name[dn - 4] = 0;
		if(!tr_join3(bin, sizeof bin, builddir, "/", name)
		|| !tr_join3(exp, sizeof exp, expdir, "/", e->d_name)
		|| !tr_join3(got, sizeof got, work, "/", name)){
			status = 1;
			continue;
		}
		if(!tr_isexec(bin)){
			printf("SKIP (not built): %s\n", name);
			status = 1;
			continue;
		}
		ran++;
		av[0] = bin;
		av[1] = NULL;
		rc = -1;
		tr_run_timeout(av, &rc, got, timeout);
		if(rc != 0){
			printf("FAIL (exit %d): %s\n", rc, name);
			show(got);
			status = 1;
		}else if(!tr_file_bytes_equal(got, exp)){
			printf("FAIL (output): %s\n", name);
			show(got);
			status = 1;
		}else
			printf("ok: %s\n", name);
	}
	closedir(d);
	tr_rmtree(work);
	printf("%d/%d stress programs checked\n", ran, total);
	return status;
}
