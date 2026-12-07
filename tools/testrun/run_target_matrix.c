/* Canonical ALEF_TARGETS matrix: resolve + toolchain.conf.
 * Replaces tests/run-target-matrix.sh
 *
 * Usage: run_target_matrix <root> <check> <stage>
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
failmsg(const char *msg)
{
	fprintf(stderr, "FAIL: target-matrix %s\n", msg);
	exit(1);
}

static void
fail_targets(const char *targets, const char *msg)
{
	fprintf(stderr, "FAIL: target-matrix ALEF_TARGETS=%s %s\n", targets, msg);
	exit(1);
}

static int
make_install_conf(const char *root, const char *targets, const char *stage)
{
	char tbuf[256], dbuf[TR_MaxPath], pbuf[64];
	char *av[16];
	int st, n = 0;

	snprintf(tbuf, sizeof tbuf, "ALEF_TARGETS=%s", targets);
	snprintf(dbuf, sizeof dbuf, "DESTDIR=%s", stage);
	tr_copy(pbuf, sizeof pbuf, "PREFIX=/usr/local");
	av[n++] = "make";
	av[n++] = "-C";
	av[n++] = (char *)root;
	av[n++] = "--no-print-directory";
	av[n++] = tbuf;
	av[n++] = "install-toolchain-conf";
	av[n++] = dbuf;
	av[n++] = pbuf;
	av[n] = NULL;
	if(tr_run(av, &st, "/dev/null") != 0)
		return -1;
	return st;
}

static int
make_print_targets(const char *root, const char *targets, const char *outpath)
{
	char tbuf[256];
	char *av[8];
	int st, n = 0;

	snprintf(tbuf, sizeof tbuf, "ALEF_TARGETS=%s", targets);
	av[n++] = "make";
	av[n++] = "-C";
	av[n++] = (char *)root;
	av[n++] = "--no-print-directory";
	av[n++] = tbuf;
	av[n++] = "print-targets";
	av[n] = NULL;
	if(tr_run(av, &st, outpath) != 0)
		return -1;
	return st;
}

static void
check_one(const char *root, const char *check, const char *stage,
    const char *targets, const char *want, int expect_dynlib, int expect_libc)
{
	char confpath[TR_MaxPath], printpath[TR_MaxPath], print[65536];
	char *av[4];
	int st;

	tr_rmtree(stage);
	if(make_install_conf(root, targets, stage) != 0)
		failmsg("install-toolchain-conf");

	if(!tr_join3(confpath, sizeof confpath, stage, "/usr/local/lib/alef/", "toolchain.conf"))
		failmsg("conf path");
	av[0] = (char *)check;
	av[1] = confpath;
	av[2] = (char *)want;
	av[3] = NULL;
	if(tr_run(av, &st, NULL) != 0 || st != 0)
		failmsg("conf check");

	if(!tr_join3(printpath, sizeof printpath, stage, "/", "print.txt"))
		failmsg("print path");
	if(make_print_targets(root, targets, printpath) != 0)
		failmsg("print-targets");
	if(tr_readfile(printpath, print, sizeof print) < 0)
		failmsg("read print-targets");

	if(expect_dynlib){
		if(!tr_contains(print, "INSTALL_HOST_DYNLIB=1"))
			fail_targets(targets, "expected INSTALL_HOST_DYNLIB=1");
	}else if(tr_contains(print, "INSTALL_HOST_DYNLIB=1"))
		fail_targets(targets, "must not set INSTALL_HOST_DYNLIB");
	if(expect_libc){
		if(!tr_contains(print, "INSTALL_CROSS_LIBC=1"))
			fail_targets(targets, "expected INSTALL_CROSS_LIBC=1");
	}else if(tr_contains(print, "INSTALL_CROSS_LIBC=1"))
		fail_targets(targets, "must not set INSTALL_CROSS_LIBC");

	printf("ok: matrix ALEF_TARGETS=%s\n", targets);
}

int
main(int argc, char **argv)
{
	const char *root, *check, *stage;

	if(argc != 4){
		fprintf(stderr, "usage: %s <root> <check> <stage>\n", argv[0]);
		return 2;
	}
	root = argv[1];
	check = argv[2];
	stage = argv[3];

	check_one(root, check, stage, "all",
	    "8080-bare,8080-cpm,amd64-bare,amd64-linux,ez80-bare,ez80-cpm,"
	    "r800-bare,r800-cpm,riscv64-bare,riscv64-linux,z180-bare,z180-cpm,"
	    "z280-bare,z280-cpm,z80-bare,z80-cpm", 1, 1);
	check_one(root, check, stage, "z80-cpm", "z80-cpm", 0, 0);
	check_one(root, check, stage, "ez80-cpm", "ez80-cpm", 0, 0);
	check_one(root, check, stage, "z80-bare", "z80-bare", 0, 0);
	check_one(root, check, stage, "amd64-linux", "amd64-linux", 1, 1);
	check_one(root, check, stage, "riscv64-linux", "riscv64-linux", 1, 1);
	check_one(root, check, stage, "amd64-linux,z80-bare", "amd64-linux,z80-bare", 1, 1);

	puts("target-matrix checks passed");
	return 0;
}
