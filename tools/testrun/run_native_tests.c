/* Compiles tests/native .l sources with alefc -6; checks exit codes.
 * Replaces tests/run-native-tests.sh
 *
 * Usage: run_native_tests <alefc> <alefinc> [sysinc] [native-dir]
 */
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned
timeout_sec(void)
{
	const char *e;
	unsigned v;

	e = getenv("ALEFC_TIMEOUT");
	if(!e || !*e)
		return 10;
	v = (unsigned)atoi(e);
	return v ? v : 10;
}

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
	const char *alefc, *alefinc, *sysinc, *srcdir;
	char expdir[TR_MaxPath], work[TR_MaxPath];
	char bin[TR_MaxPath], logpath[TR_MaxPath], src[TR_MaxPath], exppath[TR_MaxPath];
	char name[256], logbuf[8192], *av[8];
	DIR *d;
	struct dirent *e;
	int status = 0, ran = 0, total = 0, want, got, acrc;
	unsigned to;

	if(argc < 3){
		fprintf(stderr, "usage: %s <alefc> <alefinc> [sysinc] [native-dir]\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefinc = argv[2];
	sysinc = (argc >= 4 && argv[3][0]) ? argv[3] : NULL;
	srcdir = (argc >= 5) ? argv[4] : "tests/native";

	if(!tr_join(expdir, sizeof expdir, srcdir, "/expected"))
		return 2;
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-native") != 0){
		fprintf(stderr, "run_native_tests: mkdtemp failed\n");
		return 2;
	}
	tr_setenv("ALEFINC", alefinc);
	if(sysinc)
		tr_setenv("ALEF_SYSINC", sysinc);

	to = timeout_sec();
	d = opendir(expdir);
	if(!d){
		fprintf(stderr, "run_native_tests: cannot open %s\n", expdir);
		tr_rmtree(work);
		return 2;
	}
	while((e = readdir(d)) != NULL){
		size_t nlen;

		if(!endswith(e->d_name, ".exit"))
			continue;
		total++;
		nlen = strlen(e->d_name) - 5;
		if(nlen >= sizeof name){
			status = 1;
			continue;
		}
		memcpy(name, e->d_name, nlen);
		name[nlen] = 0;

		if(!tr_join3(src, sizeof src, srcdir, "/", name)
		|| strlen(src) + 3 > sizeof src){
			status = 1;
			continue;
		}
		strcat(src, ".l");
		if(!tr_isfile(src)){
			printf("SKIP (no source): %s\n", name);
			status = 1;
			continue;
		}
		ran++;
		if(!tr_join3(bin, sizeof bin, work, "/", name)){
			status = 1;
			continue;
		}
		if(!tr_join(logpath, sizeof logpath, bin, ".alefc.log")){
			status = 1;
			continue;
		}

		av[0] = (char *)alefc;
		av[1] = "-6";
		av[2] = "-o";
		av[3] = bin;
		av[4] = src;
		av[5] = NULL;
		if(tr_run_timeout(av, &acrc, logpath, to) != 0){
			printf("FAIL (spawn): %s\n", name);
			status = 1;
			continue;
		}
		if(acrc != 0){
			printf(acrc == 124 ? "FAIL (alefc -6 TIMED OUT): %s\n" : "FAIL (alefc -6): %s\n", name);
			if(tr_readfile(logpath, logbuf, sizeof logbuf) > 0)
				fputs(logbuf, stdout);
			status = 1;
			continue;
		}
		av[0] = bin;
		av[1] = NULL;
		if(tr_run(av, &got, NULL) != 0){
			printf("FAIL (run): %s\n", name);
			status = 1;
			continue;
		}
		if(!tr_join3(exppath, sizeof exppath, expdir, "/", name)
		|| strlen(exppath) + 6 > sizeof exppath){
			status = 1;
			continue;
		}
		strcat(exppath, ".exit");
		if(!tr_read_exit(exppath, &want)){
			printf("FAIL (bad expect): %s\n", name);
			status = 1;
			continue;
		}
		if(got != want){
			printf("FAIL: %s (exit %d, want %d)\n", name, got, want);
			status = 1;
			continue;
		}
		printf("ok: %s\n", name);
	}
	closedir(d);
	tr_rmtree(work);
	printf("%d/%d native tests checked\n", ran, total);
	return status;
}
