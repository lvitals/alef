/* Compile tests/native-diag sources; each must be rejected by alefc -6.
 * Those of tests/cback-diag must be rejected by the C backend.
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

/* every .l and .c of dir, compiled with flag (NULL: the C backend), is rejected,
 * saying want */
static int
rundir(const char *alefc, const char *work, const char *srcdir, const char *flag, const char *want)
{
	char src[TR_MaxPath], bin[TR_MaxPath], logpath[TR_MaxPath], logbuf[8192];
	char *av[8];
	DIR *d;
	struct dirent *e;
	int status = 0, total = 0, got, n;

	d = opendir(srcdir);
	if(!d){
		fprintf(stderr, "run_native_diag_tests: cannot open %s\n", srcdir);
		return 2;
	}
	while((e = readdir(d)) != NULL){
		if(!endswith(e->d_name, ".l") && !endswith(e->d_name, ".c"))
			continue;
		total++;
		if(!tr_join3(src, sizeof src, srcdir, "/", e->d_name)
		|| !tr_join3(bin, sizeof bin, work, "/", e->d_name)
		|| (!flag && strlen(bin) + 3 > sizeof bin)
		|| !tr_join(logpath, sizeof logpath, bin, ".alefc.log")){
			status = 1;
			continue;
		}
		if(!flag)
			strcat(bin, ".c");	/* C99 out: the C backend */
		n = 0;
		av[n++] = (char *)alefc;
		if(flag)
			av[n++] = (char *)flag;
		av[n++] = "-o";
		av[n++] = bin;
		av[n++] = src;
		av[n] = NULL;
		if(tr_run(av, &got, logpath) != 0){
			printf("FAIL (spawn): %s\n", e->d_name);
			status = 1;
			continue;
		}
		if(tr_readfile(logpath, logbuf, sizeof logbuf) < 0)
			logbuf[0] = 0;
		if(got == 0 || !strstr(logbuf, want)){
			printf("FAIL (%s): %s\n", got == 0 ? "accepted invalid input" : "another error", e->d_name);
			fputs(logbuf, stdout);
			status = 1;
		}else
			printf("ok (rejected): %s\n", e->d_name);
	}
	closedir(d);
	printf("%s: %d programs checked\n", srcdir, total);
	return status;
}

int
main(int argc, char **argv)
{
	char work[TR_MaxPath];
	int status;

	if(argc < 3 || argc > 4){
		fprintf(stderr, "usage: %s <alefc> <alefinc> [sysinc-dir]\n", argv[0]);
		return 2;
	}
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-ndiag") != 0){
		fprintf(stderr, "run_native_diag_tests: mkdtemp failed\n");
		return 2;
	}
	tr_setenv("ALEFINC", argv[2]);
	if(argc >= 4 && argv[3][0])
		tr_setenv("ALEF_SYSINC", argv[3]);
	status = rundir(argv[1], work, "tests/native-diag", "-6", "");
	status |= rundir(argv[1], work, "tests/cback-diag", NULL, "C backend: ");
	tr_rmtree(work);
	return status;
}
