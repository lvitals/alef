/* libm integration test. Replaces tests/run-libm-test.sh
 *
 * Usage: run_libm_test <path-to-alefc> <libc-dir>
 */
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
endswith_c(const char *s)
{
	size_t n = strlen(s);
	return n > 2 && s[n - 2] == '.' && s[n - 1] == 'c';
}

static int
mkdir_p(const char *path)
{
	char *av[] = { "mkdir", "-p", (char *)path, NULL };
	int rc;
	return tr_run(av, &rc, NULL) == 0 && rc == 0;
}

static void
compile_dir(const char *alefc, const char *libc, const char *b, const char *odir,
    const char *subdir, int *n)
{
	char srcdir[TR_MaxPath], src[TR_MaxPath], obj[TR_MaxPath], base[TR_MaxPath];
	char inc[8][TR_MaxPath];
	char *av[32];
	int ac, rc, i;
	DIR *d;
	struct dirent *e;

	if(!tr_join3(srcdir, sizeof srcdir, libc, "/src/", subdir)
	|| !tr_join3(inc[0], sizeof inc[0], libc, "/arch/x86_64", "")
	|| !tr_join3(inc[1], sizeof inc[1], libc, "/arch/generic", "")
	|| !tr_join3(inc[2], sizeof inc[2], libc, "/src/include", "")
	|| !tr_join3(inc[3], sizeof inc[3], libc, "/src/internal", "")
	|| !tr_join3(inc[4], sizeof inc[4], b, "/include", "")
	|| !tr_join3(inc[5], sizeof inc[5], b, "/src/internal", "")
	|| !tr_join3(inc[6], sizeof inc[6], libc, "/include", ""))
		return;

	d = opendir(srcdir);
	if(!d)
		return;
	while((e = readdir(d)) != NULL){
		size_t dn;
		if(!endswith_c(e->d_name))
			continue;
		dn = strlen(e->d_name);
		if(!tr_join3(src, sizeof src, srcdir, "/", e->d_name)
		|| !tr_copy(base, sizeof base, e->d_name))
			continue;
		base[dn - 2] = 0;
		if(!tr_join3(obj, sizeof obj, odir, "/", base)
		|| !tr_join(obj, sizeof obj, obj, ".o"))
			continue;
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "-6";
		av[ac++] = "-march=x86_64";
		av[ac++] = "-D_XOPEN_SOURCE=700";
		for(i = 0; i < 7; i++){
			av[ac++] = "-I";
			av[ac++] = inc[i];
		}
		av[ac++] = "-c";
		av[ac++] = "-o";
		av[ac++] = obj;
		av[ac++] = src;
		av[ac] = NULL;
		if(tr_run(av, &rc, "/dev/null") == 0 && rc == 0)
			(*n)++;
	}
	closedir(d);
}

int
main(int argc, char **argv)
{
	const char *alefc, *libc;
	char work[TR_MaxPath], b[TR_MaxPath], odir[TR_MaxPath], libm[TR_MaxPath];
	char blddir[TR_MaxPath], alev[TR_MaxPath];
	char t1[TR_MaxPath], t2[TR_MaxPath], t3[TR_MaxPath];
	char *objpaths[512];
	char *av[600], *tests[] = { "double-float", "long-double", "complex" };
	char bits[TR_MaxPath], vint[TR_MaxPath];
	int status = 0, n = 0, rc, ac, i, nobj;
	DIR *d;
	struct dirent *e;

	if(argc < 3){
		fprintf(stderr, "usage: %s <path-to-alefc> <libc-dir>\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	libc = argv[2];
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-libm") != 0)
		return 2;
	if(!tr_join3(b, sizeof b, work, "/b", "")
	|| !tr_join3(odir, sizeof odir, work, "/o", "")
	|| !tr_join3(bits, sizeof bits, b, "/include/bits", "")
	|| !tr_join3(vint, sizeof vint, b, "/src/internal", "")
	|| !tr_join(blddir, sizeof blddir, "BUILD_DIR=", b)
	|| !tr_join(alev, sizeof alev, "ALEFC=", alefc)
	|| !tr_join3(t1, sizeof t1, b, "/include/bits/alltypes.h", "")
	|| !tr_join3(t2, sizeof t2, b, "/include/bits/syscall.h", "")
	|| !tr_join3(t3, sizeof t3, b, "/src/internal/version.h", "")
	|| !mkdir_p(bits)
	|| !mkdir_p(vint)
	|| !mkdir_p(odir)){
		tr_rmtree(work);
		return 2;
	}

	ac = 0;
	av[ac++] = "make";
	av[ac++] = "-s";
	av[ac++] = "-C";
	av[ac++] = (char *)libc;
	av[ac++] = "ARCH=x86_64";
	av[ac++] = blddir;
	av[ac++] = alev;
	av[ac++] = t1;
	av[ac++] = t2;
	av[ac++] = t3;
	av[ac] = NULL;
	if(tr_run(av, &rc, "/dev/null") != 0 || rc != 0){
		tr_rmtree(work);
		return 1;
	}

	compile_dir(alefc, libc, b, odir, "math", &n);
	compile_dir(alefc, libc, b, odir, "complex", &n);

	if(!tr_join3(libm, sizeof libm, work, "/libm.a", "")){
		tr_rmtree(work);
		return 2;
	}
	ac = 0;
	av[ac++] = "ar";
	av[ac++] = "rcs";
	av[ac++] = libm;
	nobj = 0;
	d = opendir(odir);
	if(d){
		char path[TR_MaxPath];
		while((e = readdir(d)) != NULL && nobj < 512 && ac + 2 < 600){
			if(!strstr(e->d_name, ".o"))
				continue;
			if(!tr_join3(path, sizeof path, odir, "/", e->d_name))
				continue;
			objpaths[nobj] = strdup(path);
			if(!objpaths[nobj])
				continue;
			av[ac++] = objpaths[nobj];
			nobj++;
		}
		closedir(d);
	}
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0){
		for(i = 0; i < nobj; i++)
			free(objpaths[i]);
		tr_rmtree(work);
		return 1;
	}
	for(i = 0; i < nobj; i++)
		free(objpaths[i]);

	for(i = 0; i < 3; i++){
		char bin[TR_MaxPath], src[TR_MaxPath], log[TR_MaxPath];
		if(!tr_join3(bin, sizeof bin, work, "/", tests[i])
		|| !tr_join3(src, sizeof src, "tests/libm/", tests[i], ".c")
		|| !tr_join3(log, sizeof log, work, "/", tests[i])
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
		av[ac++] = libm;
		av[ac] = NULL;
		if(tr_run(av, &rc, log) != 0 || rc != 0){
			printf("FAIL (link): %s\n", tests[i]);
			status = 1;
			continue;
		}
		av[0] = bin;
		av[1] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0){
			printf("FAIL: %s\n", tests[i]);
			status = 1;
		}else
			printf("ok: %s\n", tests[i]);
	}

	tr_rmtree(work);
	printf("libm: %d math/complex sources compiled, 3 precision suites checked\n", n);
	return status;
}
