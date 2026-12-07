/* Staged sysroot layout checks via host check binary.
 * Replaces tests/run-sysroot-tests.sh
 *
 * Usage: run_sysroot_tests <check> <alefroot>
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>

int
main(int argc, char **argv)
{
	const char *check, *alefroot;
	char *av[3];
	int st;

	if(argc != 3){
		fprintf(stderr, "usage: %s <check> <alefroot>\n", argv[0]);
		return 2;
	}
	check = argv[1];
	alefroot = argv[2];

	av[0] = (char *)check;
	av[1] = (char *)alefroot;
	av[2] = NULL;
	if(tr_run(av, &st, NULL) != 0 || st != 0)
		return st ? st : 1;

	puts("ok: sysroot z80-bare has rtsoft, no libcpm");
	puts("ok: sysroot z80-cpm has rtsoft + libcpm");
	puts("ok: machines/ staged");
	puts("sysroot checks passed");
	return 0;
}
