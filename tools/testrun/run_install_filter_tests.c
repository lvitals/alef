/* Slim ALEF_TARGETS=z80-bare package checks via host check binaries.
 * Replaces tests/run-install-filter-tests.sh
 *
 * Usage: run_install_filter_tests <check> <checkconf> <prefixroot>
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>

int
main(int argc, char **argv)
{
	const char *check, *checkconf, *prefixroot;
	char confpath[TR_MaxPath];
	char *av[4];
	int st;

	if(argc != 4){
		fprintf(stderr, "usage: %s <check> <checkconf> <prefixroot>\n", argv[0]);
		return 2;
	}
	check = argv[1];
	checkconf = argv[2];
	prefixroot = argv[3];

	av[0] = (char *)check;
	av[1] = (char *)prefixroot;
	av[2] = NULL;
	if(tr_run(av, &st, NULL) != 0 || st != 0)
		return st ? st : 1;

	if(!tr_join3(confpath, sizeof confpath, prefixroot, "/lib/alef/", "toolchain.conf"))
		return 2;
	av[0] = (char *)checkconf;
	av[1] = confpath;
	av[2] = (char *)"z80-bare";
	av[3] = NULL;
	if(tr_run(av, &st, NULL) != 0 || st != 0)
		return st ? st : 1;

	puts("ok: z80-bare package has rtsoft + bare machines");
	puts("ok: no z80-cpm, libcpm, libalefrt.so, or alef/libc");
	puts("ok: toolchain.conf targets=z80-bare");
	puts("install-filter checks passed");
	return 0;
}
