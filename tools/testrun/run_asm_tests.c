/* Assembler/linker tests. Replaces tests/run-asm-tests.sh
 *
 * Usage: run_asm_tests <alef-as> <alef-ld>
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
	const char *alefas, *alefld;
	char srcdir[TR_MaxPath], expdir[TR_MaxPath], work[TR_MaxPath];
	char src[TR_MaxPath], obj[TR_MaxPath], bin[TR_MaxPath], log[TR_MaxPath];
	char name[256], logbuf[8192];
	char *av[8];
	DIR *d;
	struct dirent *e;
	int status = 0, ran = 0, total = 0, rc, want;

	if(argc < 3){
		fprintf(stderr, "usage: %s <alef-as> <alef-ld>\n", argv[0]);
		return 2;
	}
	alefas = argv[1];
	alefld = argv[2];
	tr_copy(srcdir, sizeof srcdir, "tests/asm");
	tr_join3(expdir, sizeof expdir, srcdir, "/expected", "");
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-asm") != 0)
		return 2;

	d = opendir(expdir);
	if(!d){
		tr_rmtree(work);
		return 2;
	}
	while((e = readdir(d)) != NULL){
		size_t nlen;

		if(!endswith(e->d_name, ".exit"))
			continue;
		total++;
		nlen = strlen(e->d_name) - 5;
		if(nlen >= sizeof name)
			continue;
		memcpy(name, e->d_name, nlen);
		name[nlen] = 0;
		if(!tr_join3(src, sizeof src, srcdir, "/", name)
		|| !tr_join(src, sizeof src, src, ".s")){
			status = 1;
			continue;
		}
		if(!tr_isfile(src)){
			printf("SKIP (no source): %s\n", name);
			status = 1;
			continue;
		}
		ran++;
		if(!tr_join3(obj, sizeof obj, work, "/", name)
		|| !tr_join(obj, sizeof obj, obj, ".o")
		|| !tr_join3(log, sizeof log, work, "/as.log", "")){
			status = 1;
			continue;
		}
		av[0] = (char *)alefas;
		av[1] = "-march=x86_64";
		av[2] = "-o";
		av[3] = obj;
		av[4] = src;
		av[5] = NULL;
		if(tr_run(av, &rc, log) != 0 || rc != 0){
			printf("FAIL (assemble): %s\n", name);
			if(tr_readfile(log, logbuf, sizeof logbuf) > 0)
				fputs(logbuf, stdout);
			status = 1;
			continue;
		}
		if(!tr_join3(bin, sizeof bin, work, "/", name)
		|| !tr_join3(log, sizeof log, work, "/link.log", "")){
			status = 1;
			continue;
		}
		av[0] = (char *)alefld;
		av[1] = "-o";
		av[2] = bin;
		av[3] = obj;
		av[4] = NULL;
		if(tr_run(av, &rc, log) != 0 || rc != 0){
			printf("FAIL (link): %s\n", name);
			if(tr_readfile(log, logbuf, sizeof logbuf) > 0)
				fputs(logbuf, stdout);
			status = 1;
			continue;
		}
		av[0] = bin;
		av[1] = NULL;
		tr_run(av, &rc, NULL);
		if(!tr_join3(log, sizeof log, expdir, "/", name)
		|| !tr_join(log, sizeof log, log, ".exit")){
			status = 1;
			continue;
		}
		if(!tr_read_exit(log, &want)){
			printf("FAIL (bad expect): %s\n", name);
			status = 1;
			continue;
		}
		if(rc != want){
			printf("FAIL: %s (exit %d, want %d)\n", name, rc, want);
			status = 1;
		}else
			printf("ok: %s\n", name);
	}
	closedir(d);
	tr_rmtree(work);
	printf("%d/%d asm tests checked\n", ran, total);
	return status;
}
