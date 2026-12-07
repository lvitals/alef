/* libposix archive split test. Replaces tests/run-libposix-test.sh
 *
 * Usage: run_libposix_test <path-to-alefc> <libc-dir>
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAXM 4096

typedef struct {
	char *v[MAXM];
	int n;
} mlist;

static int
scmp(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void
mlist_free(mlist *m)
{
	int i;
	for(i = 0; i < m->n; i++)
		free(m->v[i]);
	m->n = 0;
}

static int
load_lines(const char *path, mlist *m)
{
	char buf[TR_MaxCmd];
	char *p, *line;
	FILE *f;

	m->n = 0;
	f = fopen(path, "r");
	if(!f)
		return -1;
	while(fgets(buf, sizeof buf, f)){
		line = buf;
		while(*line == ' ' || *line == '\t')
			line++;
		if(*line == '\n' || *line == 0)
			continue;
		p = line + strlen(line);
		while(p > line && (p[-1] == '\n' || p[-1] == ' '))
			*--p = 0;
		if(m->n >= MAXM)
			break;
		m->v[m->n++] = strdup(line);
	}
	fclose(f);
	qsort(m->v, (size_t)m->n, sizeof m->v[0], scmp);
	return 0;
}

static int
load_ar(const char *archive, mlist *m, const char *tmp)
{
	char *av[] = { "ar", "t", (char *)archive, NULL };
	int st;

	if(tr_run(av, &st, tmp) != 0)
		return -1;
	return load_lines(tmp, m);
}

static int
load_expected(const char *libc, const char *platform, const char *work,
    const char *archive, mlist *m)
{
	char bld[TR_MaxPath], plat[32], log[TR_MaxPath], prefix[64], line[TR_MaxCmd];
	char platdir[TR_MaxPath];
	char *av[12], *tok, *save;
	int ac, st;
	FILE *f;

	if(!tr_join3(platdir, sizeof platdir, work, "/", platform)
	|| !tr_join(bld, sizeof bld, "BUILD_DIR=", platdir)
	|| !tr_join(plat, sizeof plat, "PLATFORM=", platform)
	|| !tr_join3(log, sizeof log, work, "/", platform)
	|| !tr_join(log, sizeof log, log, "-members.txt")
	|| !tr_join(prefix, sizeof prefix, archive, ": "))
		return -1;
	ac = 0;
	av[ac++] = "make";
	av[ac++] = "-s";
	av[ac++] = "-C";
	av[ac++] = (char *)libc;
	av[ac++] = "ARCH=x86_64";
	av[ac++] = plat;
	av[ac++] = bld;
	av[ac++] = "print-lib-members";
	av[ac] = NULL;
	if(tr_run(av, &st, log) != 0 || st != 0)
		return -1;
	m->n = 0;
	f = fopen(log, "r");
	if(!f)
		return -1;
	while(fgets(line, sizeof line, f)){
		if(strncmp(line, prefix, strlen(prefix)) != 0)
			continue;
		tok = strtok_r(line + strlen(prefix), " \t\n", &save);
		while(tok){
			if(m->n < MAXM)
				m->v[m->n++] = strdup(tok);
			tok = strtok_r(NULL, " \t\n", &save);
		}
		break;
	}
	fclose(f);
	qsort(m->v, (size_t)m->n, sizeof m->v[0], scmp);
	return 0;
}

static int
mlist_equal(const mlist *a, const mlist *b)
{
	int i;
	if(a->n != b->n)
		return 0;
	for(i = 0; i < a->n; i++)
		if(strcmp(a->v[i], b->v[i]) != 0)
			return 0;
	return 1;
}

static void
check_eq(int *status, const mlist *a, const mlist *b, const char *label)
{
	if(mlist_equal(a, b))
		printf("ok: %s\n", label);
	else{
		printf("FAIL: %s\n", label);
		*status = 1;
	}
}

static int
intersection_nonempty(const mlist *a, const mlist *b, char *out, size_t cap)
{
	int i, j, first = 1;
	out[0] = 0;
	for(i = 0, j = 0; i < a->n && j < b->n;){
		int c = strcmp(a->v[i], b->v[j]);
		if(c == 0){
			if(!first)
				strncat(out, " ", cap - strlen(out) - 1);
			strncat(out, a->v[i], cap - strlen(out) - 1);
			first = 0;
			i++;
			j++;
		}else if(c < 0)
			i++;
		else
			j++;
	}
	return out[0] != 0;
}

static int
build_platform(const char *libc, const char *alefc, const char *work, const char *plat)
{
	char bld[TR_MaxPath], log[TR_MaxPath], alev[TR_MaxPath], asv[TR_MaxPath];
	char platvar[32], alefdir[TR_MaxPath], platdir[TR_MaxPath], aspath[TR_MaxPath];
	char *av[16], *slash;
	int ac, st;

	tr_copy(alefdir, sizeof alefdir, alefc);
	slash = strrchr(alefdir, '/');
	if(slash)
		*slash = 0;
	if(!tr_join3(aspath, sizeof aspath, alefdir, "/alef-as", "")
	|| !tr_join(asv, sizeof asv, "ALEFAS=", aspath)
	|| !tr_join(alev, sizeof alev, "ALEFC=", alefc)
	|| !tr_join3(platdir, sizeof platdir, work, "/", plat)
	|| !tr_join(bld, sizeof bld, "BUILD_DIR=", platdir)
	|| !tr_join(platvar, sizeof platvar, "PLATFORM=", plat)
	|| !tr_join3(log, sizeof log, work, "/", plat)
	|| !tr_join(log, sizeof log, log, ".log"))
		return 1;
	ac = 0;
	av[ac++] = "make";
	av[ac++] = "-s";
	av[ac++] = "-C";
	av[ac++] = (char *)libc;
	av[ac++] = "-j4";
	av[ac++] = "ARCH=x86_64";
	av[ac++] = platvar;
	av[ac++] = bld;
	av[ac++] = alev;
	av[ac++] = asv;
	av[ac] = NULL;
	if(tr_run(av, &st, log) != 0 || st != 0){
		printf("FAIL (build %s)\n", plat);
		return 1;
	}
	return 0;
}

int
main(int argc, char **argv)
{
	const char *alefc, *libc;
	char work[TR_MaxPath], tmp[TR_MaxPath];
	char bare_libc_a[TR_MaxPath], unix_libc_a[TR_MaxPath], unix_posix_a[TR_MaxPath];
	char bare_posix_a[TR_MaxPath], crt1[TR_MaxPath];
	char startup[TR_MaxPath], log[TR_MaxPath], out[512], common[512];
	char i1[TR_MaxPath], i2[TR_MaxPath], i3[TR_MaxPath], i4[TR_MaxPath];
	mlist bare_libc, unix_libc, unix_posix, exp_bare, exp_posix;
	int status = 0, st, nposix;
	char *av[32];
	int ac;

	if(argc < 3){
		fprintf(stderr, "usage: %s <path-to-alefc> <libc-dir>\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	libc = argv[2];
	memset(&bare_libc, 0, sizeof bare_libc);
	memset(&unix_libc, 0, sizeof unix_libc);
	memset(&unix_posix, 0, sizeof unix_posix);
	memset(&exp_bare, 0, sizeof exp_bare);
	memset(&exp_posix, 0, sizeof exp_posix);

	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-libposix") != 0)
		return 2;
	if(!tr_join3(tmp, sizeof tmp, work, "/tmp.txt", "")
	|| !tr_join3(bare_libc_a, sizeof bare_libc_a, work, "/bare/libc.a", "")
	|| !tr_join3(unix_libc_a, sizeof unix_libc_a, work, "/unix/libc.a", "")
	|| !tr_join3(unix_posix_a, sizeof unix_posix_a, work, "/unix/libposix.a", "")
	|| !tr_join3(bare_posix_a, sizeof bare_posix_a, work, "/bare/libposix.a", "")
	|| !tr_join3(crt1, sizeof crt1, work, "/unix/crt1.o", "")
	|| !tr_join3(startup, sizeof startup, work, "/startup", "")
	|| !tr_join3(log, sizeof log, work, "/startup.log", "")
	|| !tr_join3(i1, sizeof i1, libc, "/arch/x86_64", "")
	|| !tr_join3(i2, sizeof i2, libc, "/arch/generic", "")
	|| !tr_join3(i3, sizeof i3, work, "/unix/include", "")
	|| !tr_join3(i4, sizeof i4, libc, "/include", "")){
		tr_rmtree(work);
		return 2;
	}

	if(build_platform(libc, alefc, work, "bare") != 0
	|| build_platform(libc, alefc, work, "unix") != 0){
		tr_rmtree(work);
		return 1;
	}

	load_ar(bare_libc_a, &bare_libc, tmp);
	load_ar(unix_libc_a, &unix_libc, tmp);
	load_ar(unix_posix_a, &unix_posix, tmp);
	load_expected(libc, "bare", work, "libc.a", &exp_bare);
	load_expected(libc, "unix", work, "libposix.a", &exp_posix);

	check_eq(&status, &bare_libc, &exp_bare, "bare libc.a holds exactly its C99 objects");
	check_eq(&status, &unix_libc, &bare_libc, "libc.a is identical for bare and unix");
	check_eq(&status, &unix_posix, &exp_posix, "libposix.a holds exactly the POSIX objects");

	if(tr_isfile(bare_posix_a)){
		printf("FAIL: the bare platform must not build libposix.a\n");
		status = 1;
	}else
		printf("ok: bare builds no libposix.a\n");

	if(intersection_nonempty(&unix_libc, &unix_posix, common, sizeof common)){
		printf("FAIL: objects in both archives: %s\n", common);
		status = 1;
	}else
		printf("ok: libc.a and libposix.a share no object\n");

	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-6";
	av[ac++] = "-static";
	av[ac++] = "-e";
	av[ac++] = "_start";
	av[ac++] = "-nostdlib";
	av[ac++] = "-march=x86_64";
	av[ac++] = "-D_XOPEN_SOURCE=700";
	av[ac++] = "-I";
	av[ac++] = i1;
	av[ac++] = "-I";
	av[ac++] = i2;
	av[ac++] = "-I";
	av[ac++] = i3;
	av[ac++] = "-I";
	av[ac++] = i4;
	av[ac++] = "-o";
	av[ac++] = startup;
	av[ac++] = "tests/posix/startup-threads.c";
	av[ac++] = crt1;
	av[ac++] = unix_libc_a;
	av[ac++] = unix_posix_a;
	av[ac] = NULL;
	if(tr_run(av, &st, log) != 0 || st != 0){
		printf("FAIL (link): startup program\n");
		status = 1;
	}else{
		if(!tr_join3(tmp, sizeof tmp, work, "/startup.out", "")){
			status = 1;
		}else{
			av[0] = startup;
			av[1] = NULL;
			tr_run(av, &st, tmp);
			if(tr_readfile(tmp, out, sizeof out) > 0
			&& strcmp(out, "heap ok argc=1 pid>0:1\nthread errno=7 main errno=3\n") == 0)
				printf("ok: hosted static program (crt1, TLS, stdio, malloc, errno, threads) runs\n");
			else{
				printf("FAIL: startup program exited %d printing: %s", st, out);
				status = 1;
			}
		}
	}

	/*
	 * Same threads, but in host-TCB mode: link a host libc .so (a
	 * `.so`-named symlink to libc.so.6, so alefc passes it through as
	 * DT_NEEDED). Skipped when the host has no glibc.
	 */
	{
		static const char *hostlibc[] = {
			"/usr/lib/libc.so.6", "/lib/x86_64-linux-gnu/libc.so.6",
			"/usr/lib64/libc.so.6", "/lib64/libc.so.6", NULL,
		};
		char so[TR_MaxPath], hostexe[TR_MaxPath];
		const char *found = NULL;
		int k;

		for (k = 0; hostlibc[k]; k++)
			if (tr_isfile(hostlibc[k])) {
				found = hostlibc[k];
				break;
			}
		if (!found)
			printf("skip: host-TCB threads (no host libc.so.6)\n");
		else if (!tr_join3(so, sizeof so, work, "/libhostc.so", "")
		|| !tr_join3(hostexe, sizeof hostexe, work, "/hostthreads", "")
		|| symlink(found, so) != 0) {
			printf("FAIL: host-TCB threads setup\n");
			status = 1;
		}else{
			ac = 0;
			av[ac++] = (char *)alefc;
			av[ac++] = "-6";
			av[ac++] = "-static";
			av[ac++] = "-e";
			av[ac++] = "_start";
			av[ac++] = "-nostdlib";
			av[ac++] = "-march=x86_64";
			av[ac++] = "-D_XOPEN_SOURCE=700";
			av[ac++] = "-I";
			av[ac++] = i1;
			av[ac++] = "-I";
			av[ac++] = i2;
			av[ac++] = "-I";
			av[ac++] = i3;
			av[ac++] = "-I";
			av[ac++] = i4;
			av[ac++] = "-o";
			av[ac++] = hostexe;
			av[ac++] = "tests/posix/host-threads.c";
			av[ac++] = so;
			av[ac++] = crt1;
			av[ac++] = unix_libc_a;
			av[ac++] = unix_posix_a;
			av[ac] = NULL;
			if(tr_run(av, &st, log) != 0 || st != 0){
				printf("FAIL (link): host-TCB threads program\n");
				status = 1;
			}else if(!tr_join3(tmp, sizeof tmp, work, "/hostthreads.out", "")){
				status = 1;
			}else{
				av[0] = hostexe;
				av[1] = NULL;
				tr_run_timeout(av, &st, tmp, 60);
				if(st == 0 && tr_readfile(tmp, out, sizeof out) > 0
				&& strcmp(out, "host threads bad=0 main errno=3\n") == 0)
					printf("ok: host-TCB dynamic program (glibc DT_NEEDED) runs threads\n");
				else{
					tr_readfile(tmp, out, sizeof out);
					printf("FAIL: host-TCB threads exited %d printing: %s\n", st, out);
					status = 1;
				}
			}
		}
	}

	nposix = unix_posix.n;
	mlist_free(&bare_libc);
	mlist_free(&unix_libc);
	mlist_free(&unix_posix);
	mlist_free(&exp_bare);
	mlist_free(&exp_posix);
	tr_rmtree(work);
	printf("libposix: %d POSIX objects checked\n", nposix);
	return status;
}
