/* Native sample output tests. Replaces tests/run-native-samples.sh
 *
 * Usage: run_native_samples <alefc> <samples-dir> [repeat]
 */
#include "util.h"
#include "tr_local.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
read_name(FILE *f, char *name, size_t cap)
{
	char line[512];
	char *p, *start;

	while(fgets(line, sizeof line, f)){
		p = line;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == 0 || *p == '\n' || *p == '#')
			continue;
		start = p;
		while(*p && *p != '\n' && *p != ' ' && *p != '\t')
			p++;
		if((size_t)(p - start) + 1 > cap)
			continue;
		memcpy(name, start, (size_t)(p - start));
		name[p - start] = 0;
		return 1;
	}
	return 0;
}

static int
needs_repeat(const char *name, int has_unord, int repeat)
{
	if(has_unord)
		return repeat;
	if(strstr(name, "proc") || strstr(name, "chan") || strstr(name, "task")
	|| strstr(name, "alt"))
		return repeat;
	return 1;
}

int
main(int argc, char **argv)
{
	const char *alefc, *samples;
	unsigned repeat;
	char work[TR_MaxPath], listpath[TR_MaxPath], name[256], disp[256];
	char src[TR_MaxPath], exp[TR_MaxPath], unord[TR_MaxPath];
	char bin[TR_MaxPath], log[TR_MaxPath], got[TR_MaxPath];
	char *av[8];
	FILE *list;
	int status = 0, n = 0, rc, reps, i, ok, has_unord, ac;

	if(argc < 3){
		fprintf(stderr, "usage: %s <alefc> <samples-dir> [repeat]\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	samples = argv[2];
	repeat = (argc >= 4) ? (unsigned)atoi(argv[3]) : 5;
	if(repeat == 0)
		repeat = 5;
	tr_copy(listpath, sizeof listpath, "tests/native-samples.list");
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-nsamples") != 0)
		return 2;

	list = fopen(listpath, "r");
	if(!list){
		tr_rmtree(work);
		return 2;
	}
	while(read_name(list, name, sizeof name)){
		n++;
		tr_copy(disp, sizeof disp, name);
		if(!tr_join3(src, sizeof src, samples, "/", name)
		|| !tr_join(src, sizeof src, src, ".l")
		|| !tr_join3(exp, sizeof exp, samples, "/expected/", name)
		|| !tr_join(exp, sizeof exp, exp, ".out")
		|| !tr_join3(unord, sizeof unord, samples, "/expected/", name)
		|| !tr_join(unord, sizeof unord, unord, ".unordered")){
			status = 1;
			continue;
		}
		/* `conc/x`, `lib/x`, `syntax/x`: tests/<dir>/x.l,
		 * tests/<dir>/expected/x.out */
		if(strchr(name, '/') != NULL){
			char dir[TR_MaxPath], edir[TR_MaxPath], sub[64];
			const char *base = strchr(name, '/') + 1;
			size_t nsub = (size_t)(base - 1 - name);

			if(nsub >= sizeof sub){
				status = 1;
				continue;
			}
			memcpy(sub, name, nsub);
			sub[nsub] = 0;
			tr_copy(disp, sizeof disp, base);
			if(!tr_join3(dir, sizeof dir, "tests/", sub, "/")
			|| !tr_join(edir, sizeof edir, dir, "expected/")
			|| !tr_join3(src, sizeof src, dir, base, ".l")
			|| !tr_join3(exp, sizeof exp, edir, base, ".out")
			|| !tr_join3(unord, sizeof unord, edir, base, ".unordered")){
				status = 1;
				continue;
			}
		}
		if(!tr_join3(bin, sizeof bin, work, "/", disp)
		|| !tr_join3(log, sizeof log, work, "/", disp)
		|| !tr_join(log, sizeof log, log, ".log")){
			status = 1;
			continue;
		}
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "-6";
		av[ac++] = "-o";
		av[ac++] = bin;
		av[ac++] = src;
		av[ac] = NULL;
		if(tr_run(av, &rc, log) != 0 || rc != 0){
			printf("FAIL (compile): %s\n", disp);
			status = 1;
			continue;
		}
		has_unord = tr_isfile(unord);
		reps = needs_repeat(disp, has_unord, (int)repeat);
		ok = 1;
		for(i = 0; i < reps && ok; i++){
			if(!tr_join3(got, sizeof got, work, "/", disp)
			|| !tr_join(got, sizeof got, got, ".got")){
				ok = 0;
				break;
			}
			av[0] = bin;
			av[1] = NULL;
			tr_run_timeout(av, &rc, got, 20);
			if(has_unord)
				ok = tr_sorted_file_equal(got, exp);
			else
				ok = tr_file_bytes_equal(got, exp);
		}
		if(ok)
			printf("ok: native %s (x%d)\n", disp, reps);
		else{
			printf("FAIL: native %s (run %d)\n", disp, i);
			status = 1;
		}
	}
	fclose(list);
	tr_rmtree(work);
	printf("%d native samples checked\n", n);
	return status;
}
