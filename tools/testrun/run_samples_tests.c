/* Compare built sample binaries to expected output.
 * Replaces samples/run-tests.sh
 *
 * Usage: run_samples_tests <builddir-with-sample-binaries> <expected-dir>
 */
#include "util.h"
#include "tr_local.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
endswith(const char *s, const char *suf)
{
	size_t ns, nf;
	ns = strlen(s);
	nf = strlen(suf);
	return ns >= nf && !strcmp(s + ns - nf, suf);
}

int
main(int argc, char **argv)
{
	const char *builddir, *expdir;
	char work[TR_MaxPath], bin[TR_MaxPath], got[TR_MaxPath], unord[TR_MaxPath];
	char name[256];
	char *av[4];
	DIR *d;
	struct dirent *e;
	int status = 0, ran = 0, total = 0, rc;

	if(argc < 3){
		fprintf(stderr, "usage: %s <builddir> <expected-dir>\n", argv[0]);
		return 2;
	}
	builddir = argv[1];
	expdir = argv[2];
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-samples") != 0)
		return 2;

	d = opendir(expdir);
	if(!d){
		tr_rmtree(work);
		return 2;
	}
	while((e = readdir(d)) != NULL){
		char exp[TR_MaxPath];
		size_t dn;
		if(!endswith(e->d_name, ".out"))
			continue;
		total++;
		dn = strlen(e->d_name);
		if(dn < 4 || dn - 4 >= sizeof name)
			continue;
		memcpy(name, e->d_name, dn - 4);
		name[dn - 4] = 0;
		if(!tr_join3(bin, sizeof bin, builddir, "/", name)
		|| !tr_join3(exp, sizeof exp, expdir, "/", e->d_name)
		|| !tr_join3(unord, sizeof unord, expdir, "/", name)
		|| !tr_join(unord, sizeof unord, unord, ".unordered")){
			status = 1;
			continue;
		}
		if(!tr_isexec(bin)){
			printf("SKIP (not built): %s\n", name);
			status = 1;
			continue;
		}
		ran++;
		if(!tr_join3(got, sizeof got, work, "/", name)
		|| !tr_join(got, sizeof got, got, ".got")){
			status = 1;
			continue;
		}
		av[0] = bin;
		av[1] = NULL;
		tr_run(av, &rc, got);
		if(tr_isfile(unord)){
			if(!tr_sorted_file_equal(got, exp)){
				printf("FAIL (unordered): %s\n", name);
				status = 1;
			}else
				printf("ok: %s\n", name);
		}else if(!tr_file_bytes_equal(got, exp)){
			printf("FAIL: %s\n", name);
			status = 1;
		}else
			printf("ok: %s\n", name);
	}
	closedir(d);
	tr_rmtree(work);
	printf("%d/%d samples checked\n", ran, total);
	return status;
}
