/* Switch lowering checks. Replaces tests/run-switch-lowering-test.sh
 *
 * Usage: run_switch_lowering_test <alefcc> <alefinc> <alefc>
 */
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
line_indirect_jmp(const char *line)
{
	const char *p = line;
	while(*p == ' ' || *p == '\t')
		p++;
	if(strncmp(p, "jmp", 3) != 0)
		return 0;
	p += 3;
	if(*p != ' ' && *p != '\t')
		return 0;
	while(*p == ' ' || *p == '\t')
		p++;
	if(*p != 'r')
		return 0;
	p++;
	if(!isalnum((unsigned char)*p))
		return 0;
	while(isalnum((unsigned char)*p))
		p++;
	while(*p == ' ' || *p == '\t')
		p++;
	return *p == 0 || *p == '\n';
}

static int
file_has_indirect_jmp(const char *path)
{
	FILE *f;
	char line[512];

	f = fopen(path, "r");
	if(!f)
		return 0;
	while(fgets(line, sizeof line, f)){
		if(line_indirect_jmp(line))
			return 1;
	}
	fclose(f);
	return 0;
}

int
main(int argc, char **argv)
{
	const char *alefcc, *alefinc, *alefc;
	char work[TR_MaxPath], dense[TR_MaxPath], sparse[TR_MaxPath];
	char bin[TR_MaxPath], iflag[TR_MaxPath];
	char *av[12];
	int ac, rc;

	if(argc < 4){
		fprintf(stderr, "usage: %s <alefcc> <alefinc> <alefc>\n", argv[0]);
		return 2;
	}
	alefcc = argv[1];
	alefinc = argv[2];
	alefc = argv[3];
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-switch") != 0)
		return 2;
	tr_setenv("ALEFINC", alefinc);

	/* alef-cc wants a single -Idir token (not "-I" + dir). */
	if(!tr_join(iflag, sizeof iflag, "-I", alefinc)
	|| !tr_join3(dense, sizeof dense, work, "/dense.s", "")
	|| !tr_join3(sparse, sizeof sparse, work, "/sparse.s", "")
	|| !tr_join3(bin, sizeof bin, work, "/dense", "")){
		tr_rmtree(work);
		return 2;
	}

	ac = 0;
	av[ac++] = (char *)alefcc;
	av[ac++] = "-6";
	av[ac++] = iflag;
	av[ac++] = "-S";
	av[ac++] = "-o";
	av[ac++] = dense;
	av[ac++] = "tests/native/many_cases.l";
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0){
		tr_rmtree(work);
		return 1;
	}
	av[5] = sparse;
	av[6] = "tests/native/switch_sparse.l";
	if(tr_run(av, &rc, NULL) != 0 || rc != 0){
		tr_rmtree(work);
		return 1;
	}

	if(!file_has_indirect_jmp(dense)){
		fprintf(stderr, "FAIL: dense switch did not use an indirect jump\n");
		tr_rmtree(work);
		return 1;
	}
	if(file_has_indirect_jmp(sparse)){
		fprintf(stderr, "FAIL: sparse switch unexpectedly used a jump table\n");
		tr_rmtree(work);
		return 1;
	}

	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-6";
	av[ac++] = "-march=x86_64";
	av[ac++] = "-o";
	av[ac++] = bin;
	av[ac++] = dense;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0){
		tr_rmtree(work);
		return 1;
	}
	av[0] = bin;
	av[1] = NULL;
	tr_run(av, &rc, NULL);
	if(rc != 111){
		fprintf(stderr, "FAIL: assembled dense switch exited %d, want 111\n", rc);
		tr_rmtree(work);
		return 1;
	}

	tr_rmtree(work);
	printf("ok: jump table, linear fallback, and textual assembly route\n");
	return 0;
}
