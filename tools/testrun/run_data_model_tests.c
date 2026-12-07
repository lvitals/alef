/* Compile tests/data-model/<target>.c with alef-cc -a -t <target>.
 * Replaces tests/run-data-model-tests.sh
 *
 * Usage: run_data_model_tests <alefcc> <alefinc>
 */
#include "util.h"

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
	const char *alefcc, *alefinc;
	static const char srcdir[] = "tests/data-model";
	char src[TR_MaxPath], target[64];
	char *av[8];
	DIR *d;
	struct dirent *e;
	int ran = 0, st;

	if(argc != 3){
		fprintf(stderr, "usage: %s <alefcc> <alefinc>\n", argv[0]);
		return 2;
	}
	alefcc = argv[1];
	alefinc = argv[2];

	tr_setenv("ALEFINC", alefinc);
	d = opendir(srcdir);
	if(!d){
		fprintf(stderr, "run_data_model_tests: cannot open %s\n", srcdir);
		return 2;
	}
	while((e = readdir(d)) != NULL){
		size_t nlen;

		if(!endswith(e->d_name, ".c"))
			continue;
		nlen = strlen(e->d_name) - 2;
		if(nlen >= sizeof target)
			continue;
		memcpy(target, e->d_name, nlen);
		target[nlen] = 0;
		if(!tr_join3(src, sizeof src, srcdir, "/", e->d_name)){
			closedir(d);
			return 2;
		}
		av[0] = (char *)alefcc;
		av[1] = "-a";
		av[2] = "-t";
		av[3] = target;
		av[4] = src;
		av[5] = NULL;
		if(tr_run(av, &st, NULL) != 0 || st != 0){
			fprintf(stderr, "run_data_model_tests: failed %s\n", target);
			closedir(d);
			return st ? st : 1;
		}
		printf("ok: data-model %s\n", target);
		ran++;
	}
	closedir(d);
	printf("%d/3 data-model tests checked\n", ran);
	return ran == 3 ? 0 : 1;
}
