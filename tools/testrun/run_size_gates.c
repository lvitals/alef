/* Structural absence + size gates for slim ALEF_TARGETS builds.
 * Replaces tests/run-size-gates.sh
 *
 * Usage: run_size_gates <root> <check_objs> <check_size> <build>
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
fail(const char *msg)
{
	fprintf(stderr, "FAIL: size-gates %s\n", msg);
	exit(1);
}

static int
make_goal(const char *root, char *const extra[], const char *goal, const char *outpath)
{
	char *av[32];
	int n = 0, st, i;

	av[n++] = "make";
	av[n++] = "-C";
	av[n++] = (char *)root;
	av[n++] = "--no-print-directory";
	for(i = 0; extra[i]; i++)
		av[n++] = extra[i];
	av[n++] = (char *)goal;
	av[n] = NULL;
	if(tr_run(av, &st, outpath) != 0)
		return -1;
	return st;
}

int
main(int argc, char **argv)
{
	const char *root, *check_objs, *check_size, *build;
	char list[TR_MaxPath], all_cc[TR_MaxPath], slim_dir[TR_MaxPath];
	char slim_cc[TR_MaxPath], bbuf[TR_MaxPath], goal[TR_MaxPath];
	char *av[8];
	char *extra[8];
	int st;

	if(argc != 5){
		fprintf(stderr, "usage: %s <root> <check_objs> <check_size> <build>\n", argv[0]);
		return 2;
	}
	root = argv[1];
	check_objs = argv[2];
	check_size = argv[3];
	build = argv[4];

	if(!tr_join3(list, sizeof list, build, "/", "archobjs-z80-bare.txt"))
		return 2;
	extra[0] = "ALEF_TARGETS=z80-bare";
	extra[1] = NULL;
	if(make_goal(root, extra, "print-archobjs", list) != 0)
		fail("print-archobjs");
	av[0] = (char *)check_objs;
	av[1] = list;
	av[2] = NULL;
	if(tr_run(av, &st, NULL) != 0 || st != 0)
		fail("z80-bare archobjs");
	puts("ok: z80-bare ARCHOBJS have no amd64/riscv64");

	if(!tr_join3(all_cc, sizeof all_cc, build, "/", "alef-cc-bootstrap"))
		return 2;
	if(!tr_isfile(all_cc)){
		extra[0] = "ALEF_TARGETS=all";
		extra[1] = NULL;
		if(!tr_join3(goal, sizeof goal, build, "/", "alef-cc-bootstrap"))
			return 2;
		if(make_goal(root, extra, goal, "/dev/null") != 0)
			fail("build all alef-cc-bootstrap");
	}

	if(!tr_join3(slim_dir, sizeof slim_dir, build, "/", "size-slim-z80"))
		return 2;
	tr_rmtree(slim_dir);
	if(!tr_join(bbuf, sizeof bbuf, "BUILDDIR=", slim_dir))
		return 2;
	if(!tr_join3(goal, sizeof goal, slim_dir, "/", "alef-cc-bootstrap"))
		return 2;
	extra[0] = "ALEF_TARGETS=z80-bare";
	extra[1] = bbuf;
	extra[2] = NULL;
	if(make_goal(root, extra, goal, "/dev/null") != 0)
		fail("slim alef-cc-bootstrap build");

	if(!tr_join3(slim_cc, sizeof slim_cc, slim_dir, "/", "alef-cc-bootstrap"))
		return 2;
	if(!tr_isfile(slim_cc))
		fail("missing slim alef-cc-bootstrap");

	av[0] = (char *)check_size;
	av[1] = all_cc;
	av[2] = slim_cc;
	av[3] = (char *)"alef-cc-bootstrap";
	av[4] = NULL;
	if(tr_run(av, &st, NULL) != 0 || st != 0)
		fail("alef-cc size");

	puts("size-gates checks passed");
	return 0;
}
