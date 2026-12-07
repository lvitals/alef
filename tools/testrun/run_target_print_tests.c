/* alefc --print-targets / --print-target-info checks.
 * Replaces tests/run-target-print-tests.sh
 *
 * Usage: run_target_print_tests <alefc>
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
fail(const char *msg)
{
	fprintf(stderr, "FAIL: target-print %s\n", msg);
	exit(1);
}

static int
tr_dirname(const char *path, char *out, size_t cap)
{
	const char *last;
	const char *p;
	size_t n;

	last = NULL;
	for(p = path; *p; p++){
		if(*p == '/')
			last = p;
	}
	if(!last)
		return tr_copy(out, cap, ".");
	if(last == path)
		return tr_copy(out, cap, "/");
	n = (size_t)(last - path);
	if(n + 1 > cap)
		return 0;
	memcpy(out, path, n);
	out[n] = 0;
	return 1;
}

static int
run_capture(const char *alefc, char *const extra[], char *buf, size_t cap)
{
	char dir[TR_MaxPath], log[TR_MaxPath];
	char *av[16];
	int i, st, n;

	if(tr_mkdtemp(dir, sizeof dir, "/tmp/alef-tprint") != 0)
		return -1;
	if(!tr_join3(log, sizeof log, dir, "/", "out.txt")){
		tr_rmtree(dir);
		return -1;
	}
	n = 0;
	av[n++] = (char *)alefc;
	for(i = 0; extra[i]; i++)
		av[n++] = extra[i];
	av[n] = NULL;
	if(tr_run(av, &st, log) != 0){
		tr_rmtree(dir);
		return -1;
	}
	if(tr_readfile(log, buf, cap) < 0){
		tr_rmtree(dir);
		return -1;
	}
	tr_rmtree(dir);
	return st;
}

static int
write_conf(const char *conf)
{
	FILE *f;

	f = fopen(conf, "w");
	if(!f)
		return -1;
	fputs("profile=host\n", f);
	fputs("targets=z80-bare\n", f);
	fputs("architectures=z80\n", f);
	fputs("features=obj6,rawbin,freestanding\n", f);
	fclose(f);
	return 0;
}

int
main(int argc, char **argv)
{
	const char *alefc;
	char list[65536], info[65536], err[65536];
	char confdir[TR_MaxPath], conf[TR_MaxPath];
	char *av[4];
	int rc;

	if(argc != 2){
		fprintf(stderr, "usage: %s <alefc>\n", argv[0]);
		return 2;
	}
	alefc = argv[1];

	av[0] = "--print-targets";
	av[1] = NULL;
	if(run_capture(alefc, av, list, sizeof list) < 0)
		fail("spawn print-targets");
	if(!tr_contains(list, "z80-bare"))
		fail("print-targets missing z80-bare");
	if(!tr_contains(list, "z80-cpm"))
		fail("print-targets missing z80-cpm");
	if(!tr_contains(list, "amd64-bare"))
		fail("print-targets missing amd64-bare");
	if(!tr_contains(list, "riscv64-bare"))
		fail("print-targets missing riscv64-bare");
	if(tr_contains(list, "x86_64-bare"))
		fail("print-targets listed alias x86_64-bare");
	puts("ok: --print-targets");

	/* --print-prefix: the directory above the one of alefc */
	{
		char self[4096], dir[4096], want[4096], got[4096];
		size_t k;

		if(alefc[0] == '/'){
			if(strlen(alefc) + 1 > sizeof self)
				fail("alefc path too long");
			strcpy(self, alefc);
		}else{
			if(getcwd(self, sizeof self - strlen(alefc) - 2) == NULL)
				fail("getcwd");
			strcat(self, "/");
			strcat(self, alefc);
		}
		if(!tr_dirname(self, dir, sizeof dir) || !tr_dirname(dir, want, sizeof want))
			fail("print-prefix dirname");
		av[0] = "--print-prefix";
		av[1] = NULL;
		if(run_capture(alefc, av, got, sizeof got) < 0)
			fail("spawn print-prefix");
		k = strlen(got);
		while(k > 0 && got[k - 1] == '\n')
			got[--k] = 0;
		if(strcmp(got, want) != 0){
			fprintf(stderr, "FAIL: target-print print-prefix: got '%s', want '%s'\n", got, want);
			exit(1);
		}
		puts("ok: --print-prefix");
	}

	av[0] = "--print-target-info";
	av[1] = "z80-bare";
	av[2] = NULL;
	if(run_capture(alefc, av, info, sizeof info) < 0)
		fail("spawn print-target-info");
	if(!tr_contains(info, "Target:      z80-bare"))
		fail("info Target line");
	if(!tr_contains(info, "Arch:        z80"))
		fail("info Arch line");
	if(!tr_contains(info, "Platform:    bare"))
		fail("info Platform line");
	if(!tr_contains(info, "Hosted:      no"))
		fail("info Hosted line");
	if(!tr_contains(info, "Output:      raw binary"))
		fail("info Output line");
	if(!tr_contains(info, "Runtime:     freestanding"))
		fail("info Runtime line");
	puts("ok: --print-target-info z80-bare");

	av[0] = "--print-target-info=z80-cpm";
	av[1] = NULL;
	if(run_capture(alefc, av, info, sizeof info) < 0)
		fail("spawn print-target-info=z80-cpm");
	if(!tr_contains(info, "Hosted:      yes"))
		fail("z80-cpm should be hosted");
	if(!tr_contains(info, "Runtime:     cpm"))
		fail("z80-cpm runtime");
	puts("ok: --print-target-info=z80-cpm");

	av[0] = "--print-target-info";
	av[1] = "no-such-target";
	av[2] = NULL;
	rc = run_capture(alefc, av, err, sizeof err);
	if(rc < 0)
		fail("spawn unknown info");
	if(rc == 0)
		fail("unknown info should fail");
	if(!tr_contains(err, "unknown target 'no-such-target'"))
		fail("unknown info message");
	if(!tr_contains(err, "available targets:"))
		fail("unknown info missing list");
	if(!tr_contains(err, "z80-bare"))
		fail("unknown info list incomplete");
	puts("ok: --print-target-info unknown");

	av[0] = "--target=bogus-name";
	av[1] = NULL;
	rc = run_capture(alefc, av, err, sizeof err);
	if(rc < 0)
		fail("spawn unknown --target=");
	if(rc == 0)
		fail("unknown --target= should fail");
	if(!tr_contains(err, "unknown target 'bogus-name'"))
		fail("unknown --target= message");
	if(!tr_contains(err, "available targets:"))
		fail("unknown --target= missing list");
	puts("ok: --target= unknown lists available");

	if(!tr_dirname(alefc, confdir, sizeof confdir)
	|| !tr_join3(conf, sizeof conf, confdir, "/", "test-toolchain.conf"))
		fail("conf path");
	if(write_conf(conf) != 0)
		fail("write conf");
	tr_setenv("ALEF_TOOLCHAIN_CONF", conf);
	av[0] = "--print-targets";
	av[1] = NULL;
	if(run_capture(alefc, av, list, sizeof list) < 0)
		fail("manifest print-targets");
	unlink(conf);
	if(!tr_contains(list, "z80-bare"))
		fail("manifest print-targets missing z80-bare");
	if(tr_contains(list, "z80-cpm"))
		fail("manifest print-targets should omit z80-cpm");
	if(tr_contains(list, "amd64"))
		fail("manifest print-targets should omit amd64");
	puts("ok: --print-targets reads toolchain.conf");

	if(write_conf(conf) != 0)
		fail("write conf");
	tr_setenv("ALEF_TOOLCHAIN_CONF", conf);
	av[0] = "--print-target-info";
	av[1] = "z80-cpm";
	av[2] = NULL;
	rc = run_capture(alefc, av, err, sizeof err);
	unlink(conf);
	if(rc < 0)
		fail("manifest z80-cpm info");
	if(rc == 0)
		fail("manifest should reject uninstalled z80-cpm");
	if(!tr_contains(err, "not installed"))
		fail("manifest not-installed message");
	puts("ok: --print-target-info respects toolchain.conf");

	puts("target-print checks passed");
	return 0;
}
