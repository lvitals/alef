/* Z80 native tests under CP/M. Replaces tests/run-z80-native-tests.sh
 *
 * Usage: run_z80_native_tests <alefc> <alefinc> [cpm] [rtsoft-z80.a] [cpu]
 *
 * With a cpu (another processor of the Z80 family: z180, ez80, r800, z280,
 * each its own architecture) every test is built for its product
 * --target=<cpu>-cpm, with that processor's rtsoft, and run under
 * cpm -m <cpu>.
 */
#include "util.h"
#include "tr_local.h"

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int
abspath(const char *in, char *out, size_t cap)
{
	char resolved[PATH_MAX];

	if(realpath(in, resolved) == NULL)
		return !tr_copy(out, cap, in);
	return tr_copy(out, cap, resolved);
}

static int
read_name(FILE *f, char *name, size_t cap)
{
	char line[512];
	char *p, *start;

	while(fgets(line, sizeof line, f)){
		p = line;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == 0 || *p == '\n' || *p == '#')
			continue;
		start = p;
		while(*p && *p != '\n' && *p != ' ' && *p != '\t')
			p++;
		if((size_t)(p - start) + 1 > cap)
			continue;
		memcpy(name, start, (size_t)(p - start));
		name[p - start] = 0;
		return 1;
	}
	return 0;
}

static int
want_exit(const char *name, int *out)
{
	char path[TR_MaxPath];

	if(tr_join3(path, sizeof path, "tests/z80-native-expected/", name, ".exit")
	&& tr_isfile(path) && tr_read_exit(path, out))
		return 1;
	return tr_join3(path, sizeof path, "tests/native/expected/", name, ".exit")
	    && tr_isfile(path) && tr_read_exit(path, out);
}

static const char *cpu;	/* NULL: the default one */

/*
 * Run com under the emulator from com's own (temporary) directory: a
 * program that creates CP/M files (tests/z80c/cpm-files.c) writes them
 * there, not into the repository.
 */
static int
run_one(const char *cpm, const char *com, const char *label, int want)
{
	char *av[8], cwd[PATH_MAX], emu[PATH_MAX], prog[PATH_MAX], dir[PATH_MAX], *sep;
	int rc = -1, ac = 0, moved = 0;

	if(!realpath(com, prog) || getcwd(cwd, sizeof cwd) == NULL){
		printf("FAIL: %s (cannot resolve %s)\n", label, com);
		return 1;
	}
	/* the emulator by path: a bare name stays a PATH lookup */
	if(strchr(cpm, '/') == NULL || !realpath(cpm, emu))
		snprintf(emu, sizeof emu, "%s", cpm);
	snprintf(dir, sizeof dir, "%s", prog);
	sep = strrchr(dir, '/');
	if(sep && sep != dir)
		*sep = 0;
	av[ac++] = emu;
	av[ac++] = "-h";
	if(cpu) {
		av[ac++] = "-m";
		av[ac++] = (char *)cpu;
	}
	av[ac++] = prog;
	av[ac] = NULL;
	if(chdir(dir) == 0)
		moved = 1;
	tr_run(av, &rc, "/dev/null");
	if(moved && chdir(cwd) != 0){
		printf("FAIL: %s (cannot return to %s)\n", label, cwd);
		return 1;
	}
	if(rc != want){
		printf("FAIL: %s (exit %d, want %d)\n", label, rc, want);
		return 1;
	}
	return 0;
}

/*
 * The console text of a CP/M run as lines: CR dropped, and the
 * terminal's escape sequences (the emulator's closing ESC [ 0 m).
 */
static int
cpmtext(const char *path)
{
	static char buf[65536];
	char *p, *q;
	int n;
	FILE *f;

	n = tr_readfile(path, buf, sizeof buf);
	if(n < 0)
		return 0;
	for(p = q = buf; p < buf + n; p++) {
		if(*p == '\r')
			continue;
		if(*p == 033 && p + 1 < buf + n && p[1] == '[') {
			for(p += 2; p < buf + n && !(*p >= '@' && *p <= '~'); p++)
				;
			continue;
		}
		*q++ = *p;
	}
	f = fopen(path, "w");
	if(f == NULL)
		return 0;
	fwrite(buf, 1, (size_t)(q - buf), f);
	return fclose(f) == 0;
}

/*
 * tests/z80-conc.list: concurrent programs (Alef proc/task/chan/alt/par
 * over the portable libalef), each line `<dir>/<name>` - tests/conc/x,
 * or samples/x - and the processors it is not for (`!8080`: does not
 * fit its memory). Their lines are compared in any order, as the
 * scheduler's interleaving is not part of a program's meaning; the
 * expected text is tests/z80-conc-expected/<name>.out when the family's
 * 16-bit int gives other results, else the program's own.
 */
static int
conctests(const char *alefc, const char *cpuarg, const char *rtpath, const char *cpm,
	const char *work, int *ran)
{
	char line[512], name[256], dir[256], src[TR_MaxPath], expect[TR_MaxPath];
	char com[TR_MaxPath], out[TR_MaxPath], label[320], *p, *slash, *tok;
	char *av[16];
	FILE *list;
	int rc, ac, skip, status = 0;

	list = fopen("tests/z80-conc.list", "r");
	if(list == NULL)
		return 0;
	while(status == 0 && fgets(line, sizeof line, list)) {
		p = line;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == 0 || *p == '\n' || *p == '#')
			continue;
		tok = strtok(p, " \t\n");
		slash = strchr(tok, '/');
		if(slash == NULL || !tr_copy(name, sizeof name, slash + 1))
			continue;
		*slash = 0;
		tr_copy(dir, sizeof dir, tok);
		skip = 0;
		while((tok = strtok(NULL, " \t\n")) != NULL)
			if(tok[0] == '!' && !strcmp(tok + 1, cpu ? cpu : "z80"))
				skip = 1;
		if(skip)
			continue;
		if(!strcmp(dir, "samples"))
			tr_join3(src, sizeof src, "samples/", name, ".l");
		else {
			tr_join3(src, sizeof src, "tests/", dir, "/");
			tr_join3(src, sizeof src, src, name, ".l");
		}
		tr_join3(expect, sizeof expect, "tests/z80-conc-expected/", name, ".out");
		if(!tr_isfile(expect)) {
			if(!strcmp(dir, "samples"))
				tr_join3(expect, sizeof expect, "samples/expected/", name, ".out");
			else {
				tr_join3(expect, sizeof expect, "tests/", dir, "/expected/");
				tr_join3(expect, sizeof expect, expect, name, ".out");
			}
		}
		tr_join3(com, sizeof com, work, "/conc-", name);
		tr_join(out, sizeof out, com, ".out");
		tr_join(com, sizeof com, com, ".com");
		tr_join3(label, sizeof label, cpu ? cpu : "z80", " ", src);
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "-6";
		av[ac++] = (char *)cpuarg;
		av[ac++] = "-static";
		av[ac++] = "-o";
		av[ac++] = com;
		av[ac++] = src;
		av[ac++] = (char *)rtpath;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0) {
			printf("FAIL: compile %s\n", label);
			status = 1;
			break;
		}
		ac = 0;
		av[ac++] = (char *)cpm;
		if(cpu) {
			av[ac++] = "-m";
			av[ac++] = (char *)cpu;
		}
		av[ac++] = com;
		av[ac] = NULL;
		if(tr_run_timeout(av, &rc, out, 300) != 0 || !cpmtext(out) ||
		   !tr_sorted_file_equal(out, expect)) {
			printf("FAIL: %s (output differs from %s)\n", label, expect);
			status = 1;
			break;
		}
		printf("ok: %s\n", label);
		(*ran)++;
	}
	fclose(list);
	return status;
}

/* a test's header names cpu in a `not:` line */
static int
notfor(const char *text, const char *cpu)
{
	const char *p, *e;
	size_t n;

	p = strstr(text, "not:");
	if(p == NULL)
		return 0;
	p += 4;
	e = strchr(p, '\n');
	if(e == NULL)
		e = p + strlen(p);
	n = strlen(cpu);
	for(; p < e; p++)
		if(strncmp(p, cpu, n) == 0 && (p[n] == ' ' || p[n] == '\t' || p + n == e) &&
		   (p[-1] == ' ' || p[-1] == '\t' || p[-1] == ':'))
			return 1;
	return 0;
}

int
main(int argc, char **argv)
{
	const char *alefinc, *cpm, *rtsoft;
	char alefc[TR_MaxPath], rtpath[TR_MaxPath], work[TR_MaxPath];
	char listpath[TR_MaxPath], name[256], src[TR_MaxPath], com[TR_MaxPath];
	char destdir[TR_MaxPath], sysinc[TR_MaxPath], alev[TR_MaxPath];
	char sysroot[TR_MaxPath];
	char *av[16];
	FILE *list;
	int status = 0, ran = 0, rc, ac, want;
	char first[256], label[320], cpuarg[64];

	first[0] = 0;
	if(argc < 3){
		fprintf(stderr, "usage: %s <alefc> <alefinc> [cpm] [rtsoft-z80.a] [cpu]\n", argv[0]);
		return 2;
	}
	if(!abspath(argv[1], alefc, sizeof alefc))
		return 2;
	alefinc = argv[2];
	cpm = (argc >= 4) ? argv[3] : "build/cpm";
	rtsoft = (argc >= 5) ? argv[4] : "build/rtsoft-z80.a";
	cpu = (argc >= 6) ? argv[5] : NULL;
	snprintf(cpuarg, sizeof cpuarg, "--target=%s-cpm", cpu ? cpu : "z80");
	if(!abspath(rtsoft, rtpath, sizeof rtpath))
		return 2;

	if(!tr_on_path(cpm)){
		printf("SKIP: CP/M emulator not found: %s\n", cpm);
		return 0;
	}
	if(!tr_isfile(rtpath)){
		printf("FAIL: z80 soft-runtime archive not found: %s (make $(BUILDDIR)/rtsoft-z80.a)\n",
		    rtpath);
		return 1;
	}
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-z80") != 0)
		return 2;

	if(!tr_join3(sysroot, sizeof sysroot, work, "/sysroot", "")
	|| !tr_join(destdir, sizeof destdir, "DESTDIR=", sysroot)
	|| !tr_join(alev, sizeof alev, "ALEFC=", alefc)){
		tr_rmtree(work);
		return 2;
	}
	ac = 0;
	av[ac++] = "make";
	av[ac++] = "-s";
	av[ac++] = "-C";
	av[ac++] = "libc";
	av[ac++] = "ARCH=z80";
	av[ac++] = alev;
	av[ac++] = "PREFIX=/usr";
	av[ac++] = destdir;
	av[ac++] = "install-headers";
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0){
		tr_rmtree(work);
		return 1;
	}
	tr_join3(sysinc, sizeof sysinc, work, "/sysroot/usr/lib/alef/include", "");
	tr_setenv("ALEF_SYSINC", sysinc);
	/* This is a cross sysroot: never let cpp fall back to host headers. */
	tr_setenv("ALEF_NOSTDINC", "1");
	tr_setenv("ALEFINC", alefinc);

	tr_copy(listpath, sizeof listpath, "tests/z80-native.list");
	list = fopen(listpath, "r");
	if(!list){
		tr_rmtree(work);
		return 2;
	}
	while(read_name(list, name, sizeof name)){
		if(!first[0])
			tr_copy(first, sizeof first, name);
		if(!tr_join3(src, sizeof src, "tests/native/", name, ".l")
		|| !tr_join3(com, sizeof com, work, "/", name)
		|| !tr_join(com, sizeof com, com, ".com")){
			status = 1;
			break;
		}
		ac = 0;
		av[ac++] = alefc;
		av[ac++] = "-6";
		av[ac++] = cpuarg;
		av[ac++] = "-static";
		av[ac++] = "-o";
		av[ac++] = com;
		av[ac++] = src;
		av[ac++] = rtpath;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0){
			printf("FAIL: compile z80 %s\n", name);
			status = 1;
			break;
		}
		if(!want_exit(name, &want)){
			printf("FAIL: no expect for %s\n", name);
			status = 1;
			break;
		}
		if(!tr_join(label, sizeof label, cpu ? cpu : "z80", " ")
		|| !tr_join(label, sizeof label, label, name)){
			status = 1;
			break;
		}
		if(run_one(cpm, com, label, want) != 0){
			status = 1;
			break;
		}
		printf("ok: %s %s\n", cpu ? cpu : "z80", name);
		ran++;
	}
	fclose(list);

	/*
	 * C programs of the family's data model (int 16, long 32, long long
	 * 64): tests/z80c/<name>.c, the exit code in an `expect: N` line
	 * of its header comment, built against the Z80 libc headers staged
	 * above; a `not: cpu ...` line names the processors it is not for
	 * (it does not fit there).
	 */
	if(status == 0) {
		struct dirent **names;
		char text[512], *e;
		int k, n;

		n = scandir("tests/z80c", &names, NULL, alphasort);
		for(k = 0; k < n; k++) {
			size_t len = strlen(names[k]->d_name);

			if(status == 0 && len > 2 && !strcmp(names[k]->d_name + len - 2, ".c")) {
				tr_join3(src, sizeof src, "tests/z80c/", names[k]->d_name, "");
				tr_join3(com, sizeof com, work, "/", names[k]->d_name);
				tr_join(com, sizeof com, com, ".com");
				if(tr_readfile(src, text, sizeof text) <= 0 ||
				   (e = strstr(text, "expect:")) == NULL) {
					printf("FAIL: no expect in %s\n", src);
					status = 1;
				} else if(notfor(text, cpu ? cpu : "z80")) {
					printf("skip: %s %s (not for it)\n", cpu ? cpu : "z80", names[k]->d_name);
				} else {
					char also[4][TR_MaxPath], *a, *ae;
					int nalso = 0;

					want = atoi(e + 7);
					ac = 0;
					av[ac++] = alefc;
					av[ac++] = "-6";
					av[ac++] = cpuarg;
					av[ac++] = "-static";
					av[ac++] = "-o";
					av[ac++] = com;
					av[ac++] = src;
					/* `also: a.c b.c`: more units of the same program */
					if((a = strstr(text, "also:")) != NULL) {
						a += 5;
						while(nalso < 4) {
							while(*a == ' ' || *a == '\t')
								a++;
							for(ae = a; *ae && *ae != ' ' && *ae != '\t' && *ae != '\n'; ae++)
								;
							if(ae == a)
								break;
							snprintf(also[nalso], TR_MaxPath, "tests/z80c/%.*s", (int)(ae - a), a);
							av[ac++] = also[nalso++];
							a = ae;
						}
					}
					av[ac++] = rtpath;
					av[ac] = NULL;
					tr_join3(label, sizeof label, cpu ? cpu : "z80", " ", names[k]->d_name);
					if(tr_run(av, &rc, NULL) != 0 || rc != 0) {
						printf("FAIL: compile %s\n", label);
						status = 1;
					} else if(run_one(cpm, com, label, want) != 0)
						status = 1;
					else {
						printf("ok: %s\n", label);
						ran++;
					}
				}
			}
			free(names[k]);
		}
		if(n > 0)
			free(names);
	}

	if(status == 0)
		status = conctests(alefc, cpuarg, rtpath, cpm, work, &ran);

	/* the spellings of the target: once, for the default cpu */
	if(status == 0 && first[0] && !cpu){
		char compat[TR_MaxPath];

		if(!tr_join3(src, sizeof src, "tests/native/", first, ".l"))
			status = 1;
		else if(!want_exit(first, &want))
			status = 1;
		else if(!tr_join3(compat, sizeof compat, work, "/compat-march.com", ""))
			status = 1;
		else {
			ac = 0;
			av[ac++] = alefc;
			av[ac++] = "-6";
			av[ac++] = "-march=z80";
			av[ac++] = "-static";
			av[ac++] = "-o";
			av[ac++] = compat;
			av[ac++] = src;
			av[ac++] = rtpath;
			av[ac] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				status = 1;
			else if(run_one(cpm, compat, "-march=z80 compat", want) != 0)
				status = 1;
			else if(!tr_join3(compat, sizeof compat, work, "/compat-triple.com", ""))
				status = 1;
			else{
				printf("ok: -march=z80 compat (%s)\n", first);
				ran++;
				ac = 0;
				av[ac++] = alefc;
				av[ac++] = "-6";
				av[ac++] = "--target=z80-unknown-cpm";
				av[ac++] = "-static";
				av[ac++] = "-o";
				av[ac++] = compat;
				av[ac++] = src;
				av[ac++] = rtpath;
				av[ac] = NULL;
				if(tr_run(av, &rc, NULL) != 0 || rc != 0)
					status = 1;
				else if(run_one(cpm, compat, "--target=z80-unknown-cpm", want) != 0)
					status = 1;
				else{
					printf("ok: --target=z80-unknown-cpm (%s)\n", first);
					ran++;
				}
			}
		}
	}

	tr_rmtree(work);
	printf("%d Z80 C/Alef tests checked under CP/M%s%s%s\n", ran,
		cpu ? " for " : "", cpu ? cpu : "", cpu ? "-cpm" : "");
	return status;
}
