/* Integration test for alef/libc via staged sysroot layout.
 * Replaces tests/run-alef-libc-test.sh
 *
 * Usage: run_alef_libc_test <path-to-alefc> <repo-alefinc-dir>
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

static int
abspath(const char *in, char *out, size_t cap)
{
	char resolved[PATH_MAX];

	if(realpath(in, resolved) == NULL)
		return !tr_copy(out, cap, in);
	return tr_copy(out, cap, resolved);
}

int
run_alef_libc_test_main(int argc, char **argv)
{
	const char *alefinc;
	char alefc[TR_MaxPath], root[TR_MaxPath], work[TR_MaxPath];
	char sysroot[TR_MaxPath], inc[TR_MaxPath], lib[TR_MaxPath], lang[TR_MaxPath];
	char testbin[TR_MaxPath], mainc[TR_MaxPath];
	char p1[TR_MaxPath], p2[TR_MaxPath], langpath[TR_MaxPath];
	char destdir[TR_MaxPath];
	char *mav[16];
	int status, ac;

	if(argc < 3){
		fprintf(stderr, "usage: %s <path-to-alefc> <repo-alefinc-dir>\n", argv[0]);
		return 2;
	}
	if(!abspath(argv[1], alefc, sizeof alefc))
		return 2;
	alefinc = argv[2];
	(void)alefinc;
	if(!tr_copy(root, sizeof root, ".") || tr_mkdtemp(work, sizeof work, "/tmp/alef-libc") != 0)
		return 2;

	ac = 0;
	mav[ac++] = "make";
	mav[ac++] = "-s";
	mav[ac++] = "-C";
	mav[ac++] = root;
	mav[ac++] = "install-alef-libc";
	if(!tr_join(destdir, sizeof destdir, "DESTDIR=", work)){
		tr_rmtree(work);
		return 2;
	}
	mav[ac++] = destdir;
	mav[ac++] = "PREFIX=/usr";
	mav[ac++] = "LIBCARCH=x86_64";
	mav[ac] = NULL;
	if(tr_run(mav, &status, NULL) != 0 || status != 0){
		tr_rmtree(work);
		return 1;
	}

	if(!tr_join3(sysroot, sizeof sysroot, work, "/usr/lib/alef", "")
	|| !tr_join3(inc, sizeof inc, sysroot, "/include", "")
	|| !tr_join3(lib, sizeof lib, sysroot, "/lib/libc.a", "")
	|| !tr_join3(lang, sizeof lang, sysroot, "/include/alef", "")
	|| !tr_copy(mainc, sizeof mainc, "tests/alef-libc/strlen-main.c")
	|| !tr_join3(testbin, sizeof testbin, work, "/strlen-test", ""))
		goto bad;

	tr_join3(p1, sizeof p1, inc, "/string.h", "");
	tr_join3(p2, sizeof p2, inc, "/bits/alltypes.h", "");
	tr_join3(lang, sizeof lang, sysroot, "/include/alef/alef.h", "");
	tr_join3(langpath, sizeof langpath, sysroot, "/include/alef", "");
	if(!tr_isfile(p1) || !tr_isfile(p2) || !tr_isfile(lib) || !tr_isfile(lang))
		goto bad;

	tr_setenv("ALEFINC", langpath);
	tr_setenv("ALEF_NOSTDINC", "1");
	tr_setenv("ALEFC_CSTD", "c17");
	unsetenv("ALEF_SYSINC");

	ac = 0;
	mav[ac++] = alefc;
	mav[ac++] = "-6";
	mav[ac++] = "-static";
	mav[ac++] = "-I";
	mav[ac++] = inc;
	mav[ac++] = "-o";
	mav[ac++] = testbin;
	mav[ac++] = mainc;
	mav[ac++] = lib;
	mav[ac] = NULL;
	if(tr_run(mav, &status, NULL) != 0 || status != 0){
		tr_rmtree(work);
		return 1;
	}
	mav[0] = testbin;
	mav[1] = NULL;
	if(tr_run(mav, &status, NULL) != 0 || status != 0){
		tr_rmtree(work);
		return 1;
	}
	tr_rmtree(work);
	printf("ok: alef/libc bare via staged %s (include/bits + libc.a)\n", sysroot);
	return 0;
bad:
	tr_rmtree(work);
	return 1;
}

int
main(int argc, char **argv)
{
	return run_alef_libc_test_main(argc, argv);
}
