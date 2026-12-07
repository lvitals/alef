/* Compile tests/native-diag sources; each must be rejected by alefc -6.
 * Replaces tests/run-native-diag-tests.sh
 *
 * Usage: run_native_diag_tests <alefc> <alefinc> [sysinc-dir]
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
	const char *alefc, *alefinc, *sysinc;
	static const char srcdir[] = "tests/native-diag";
	char work[TR_MaxPath], src[TR_MaxPath], bin[TR_MaxPath], logpath[TR_MaxPath];
	char name[256], logbuf[8192];
	char *av[8];
	DIR *d;
	struct dirent *e;
	int status = 0, ran = 0, total = 0, got;

	if(argc < 3 || argc > 4){
		fprintf(stderr, "usage: %s <alefc> <alefinc> [sysinc-dir]\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefinc = argv[2];
	sysinc = (argc >= 4 && argv[3][0]) ? argv[3] : NULL;

	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-ndiag") != 0){
		fprintf(stderr, "run_native_diag_tests: mkdtemp failed\n");
		return 2;
	}
	tr_setenv("ALEFINC", alefinc);
	if(sysinc)
		tr_setenv("ALEF_SYSINC", sysinc);

	d = opendir(srcdir);
	if(!d){
		fprintf(stderr, "run_native_diag_tests: cannot open %s\n", srcdir);
		tr_rmtree(work);
		return 2;
	}
	while((e = readdir(d)) != NULL){
		size_t nlen;

		if(!endswith(e->d_name, ".l"))
			continue;
		total++;
		nlen = strlen(e->d_name) - 2;
		if(nlen >= sizeof name){
			status = 1;
			continue;
		}
		memcpy(name, e->d_name, nlen);
		name[nlen] = 0;
		ran++;
		if(!tr_join3(src, sizeof src, srcdir, "/", e->d_name)
		|| !tr_join3(bin, sizeof bin, work, "/", name)
		|| !tr_join(logpath, sizeof logpath, bin, ".alefc.log")){
			status = 1;
			continue;
		}
		av[0] = (char *)alefc;
		av[1] = "-6";
		av[2] = "-o";
		av[3] = bin;
		av[4] = src;
		av[5] = NULL;
		if(tr_run(av, &got, logpath) != 0){
			printf("FAIL (spawn): %s\n", name);
			status = 1;
			continue;
		}
		if(got == 0){
			printf("FAIL (accepted invalid input): %s\n", name);
			if(tr_readfile(logpath, logbuf, sizeof logbuf) > 0)
				fputs(logbuf, stdout);
			status = 1;
		}else
			printf("ok (rejected): %s\n", name);
	}
	closedir(d);
	tr_rmtree(work);
	printf("%d/%d native-backend diagnostic programs checked\n", ran, total);
	return status;
}
