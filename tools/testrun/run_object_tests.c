/* alefc -6 object-file mode checks (tests/objmode).
 * Replaces tests/run-object-tests.sh
 *
 * Usage: run_object_tests <alefc> <alefinc> [sysinc-dir]
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char srcdir[] = "tests/objmode";
static const unsigned char wantmagic[8] = {
	0x41, 0x4c, 0x45, 0x46, 0x36, 0x4f, 0x42, 0x0a
};

static int
status;

static int
magic_ok(const char *path)
{
	unsigned char buf[8];
	FILE *f;
	size_t n;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	n = fread(buf, 1, 8, f);
	fclose(f);
	if(n != 8)
		return 0;
	return memcmp(buf, wantmagic, 8) == 0;
}

static void
check_objmode(const char *alefc, const char *name, char *work)
{
	char src[TR_MaxPath], out[TR_MaxPath], log[TR_MaxPath];
	char logbuf[8192];
	char *av[8];
	int st;

	if(!tr_join3(src, sizeof src, srcdir, "/", name)
	|| !tr_join3(out, sizeof out, work, "/", name)
	|| !tr_join(log, sizeof log, out, ".log")){
		status = 1;
		return;
	}
	strcat(src, ".l");
	strcat(out, ".o");
	av[0] = (char *)alefc;
	av[1] = "-6";
	av[2] = "-o";
	av[3] = out;
	av[4] = src;
	av[5] = NULL;
	if(tr_run(av, &st, log) != 0 || st != 0){
		printf("FAIL (alefc -6 -o *.o should succeed): %s\n", name);
		if(tr_readfile(log, logbuf, sizeof logbuf) > 0)
			fputs(logbuf, stdout);
		status = 1;
		return;
	}
	if(!magic_ok(out)){
		printf("FAIL: %s.o does not start with obj6's own magic\n", name);
		status = 1;
		return;
	}
	printf("ok (object): %s\n", name);
}

static void
check_exemode_rejects(const char *alefc, const char *name, char *work)
{
	char src[TR_MaxPath], out[TR_MaxPath], log[TR_MaxPath];
	char *av[8];
	int st;

	if(!tr_join3(src, sizeof src, srcdir, "/", name)
	|| !tr_join3(out, sizeof out, work, "/", name)
	|| !tr_join(log, sizeof log, out, ".exe.log")){
		status = 1;
		return;
	}
	strcat(src, ".l");
	strcat(out, ".exe");
	av[0] = (char *)alefc;
	av[1] = "-6";
	av[2] = "-o";
	av[3] = out;
	av[4] = src;
	av[5] = NULL;
	if(tr_run(av, &st, log) != 0){
		status = 1;
		return;
	}
	if(st == 0){
		printf("FAIL: %s compiled straight to an executable despite an unresolved extern reference\n", name);
		status = 1;
		return;
	}
	printf("ok (exe correctly refused): %s\n", name);
}

int
main(int argc, char **argv)
{
	const char *alefc, *alefinc, *sysinc;
	char work[TR_MaxPath];

	if(argc < 3 || argc > 4){
		fprintf(stderr, "usage: %s <alefc> <alefinc> [sysinc-dir]\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefinc = argv[2];
	sysinc = (argc >= 4) ? argv[3] : "";

	status = 0;
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-obj") != 0)
		return 2;
	tr_setenv("ALEFINC", alefinc);
	tr_setenv("ALEF_SYSINC", sysinc);

	check_objmode(alefc, "externref", work);
	check_objmode(alefc, "mainwithextern", work);
	check_objmode(alefc, "funcptr_reloc", work);
	check_objmode(alefc, "unistd_mkstemp", work);
	check_exemode_rejects(alefc, "mainwithextern", work);

	tr_rmtree(work);
	printf("object-file tests: %s\n", status == 0 ? "ok" : "FAILED");
	return status;
}
