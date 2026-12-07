/* Z80-family processors (8080, Z80, Z180, eZ80, R800, Z280), each its own
 * architecture: alef-as/alef-ld -march=<cpu> encodings and rejections, the
 * emulator running programs under `cpm -m <cpu>`, and the driver.
 *
 * Every processor has its own directory, written from its specification:
 *   tests/cpus/<cpu>/encodings  instruction | n80 spelling or - | hex bytes
 *   tests/cpus/<cpu>/rejects    instructions it must not assemble
 *   tests/cpus/<cpu>/<name>.s   a bare program; its header says
 *                               `; expect: N` (L at HALT, cpm's exit code)
 *                               or `; stop: text` (how the run must stop),
 *                               optionally `; output: text` and `; cpm`
 *                               (a CP/M program at 0x100, with BDOS)
 * When the next80 assembler n80 is available, every encoding with an n80
 * spelling is also checked against what it assembles.
 *
 * Usage: run_cpu_tests <alef-as> <alef-ld> <cpm> <alefc> <testdir> [n80] [cpu...]
 * With cpus named, only those directories run (make test-cpu-<cpu>), and
 * the driver checks are skipped.
 */
#include "util.h"
#include "tr_local.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const allcpus[] = { "8080", "z80", "z180", "ez80", "r800", "z280" };

static char work[TR_MaxPath];

static int
writefile(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if(!f)
		return 0;
	fputs(text, f);
	return fclose(f) == 0;
}

static void
tohex(const char *path, char *out, size_t cap)
{
	FILE *f = fopen(path, "rb");
	size_t n = 0;
	int c;

	out[0] = 0;
	if(!f)
		return;
	while((c = getc(f)) != EOF && n + 3 < cap)
		n += (size_t)snprintf(out + n, cap - n, "%02x", c);
	fclose(f);
}

/* alef-as + alef-ld --format=bin; hex of the image, "" on failure */
static int
alefbytes(const char *as, const char *ld, const char *cpu, const char *insn,
	char *hex, size_t cap, char *errpath)
{
	char src[TR_MaxPath], obj[TR_MaxPath], bin[TR_MaxPath], text[256];
	char cpuarg[64];
	char *av[16];
	int rc;

	tr_join(src, sizeof src, work, "/t.s");
	tr_join(obj, sizeof obj, work, "/t.o");
	tr_join(bin, sizeof bin, work, "/t.bin");
	tr_join(errpath, TR_MaxPath, work, "/as.err");
	snprintf(text, sizeof text, "\t.text\n\t%s\nx:\n", insn);
	snprintf(cpuarg, sizeof cpuarg, "-march=%s", cpu);
	if(!writefile(src, text))
		return 0;
	av[0] = (char *)as; av[1] = cpuarg;
	av[2] = "-o"; av[3] = obj; av[4] = src; av[5] = NULL;
	if(tr_run(av, &rc, errpath) != 0 || rc != 0)
		return 0;
	av[0] = (char *)ld; av[1] = cpuarg; av[2] = "--format=bin";
	av[3] = "-e"; av[4] = "x"; av[5] = "-o"; av[6] = bin; av[7] = obj; av[8] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return 0;
	tohex(bin, hex, cap);
	return 1;
}

static int
n80bytes(const char *n80, const char *cpu, const char *insn, char *hex, size_t cap)
{
	char src[TR_MaxPath], bin[TR_MaxPath], text[256];
	char *av[8];
	int rc;

	tr_join(src, sizeof src, work, "/n.asm");
	tr_join(bin, sizeof bin, work, "/n.bin");
	/* n80 has no Z180; its eZ80 carries every Z180 instruction. The
	 * 8080 in Intel syntax (.8080), so the table meets Intel's names. */
	if(!strcmp(cpu, "z180"))
		cpu = "ez80";
	if(!strcmp(cpu, "8080"))
		snprintf(text, sizeof text, "\t.8080\n\t%s\n\tend\n", insn);
	else
		snprintf(text, sizeof text, "\t.cpu %s\n\t%s\n\tend\n", cpu, insn);
	if(!writefile(src, text))
		return 0;
	av[0] = (char *)n80; av[1] = src; av[2] = bin; av[3] = "-z"; av[4] = "-q"; av[5] = NULL;
	if(tr_run(av, &rc, "/dev/null") != 0 || rc != 0)
		return 0;
	tohex(bin, hex, cap);
	return 1;
}


/* trim spaces in place; returns the start */
static char *
trim(char *p)
{
	char *e;

	while(isspace((unsigned char)*p))
		p++;
	e = p + strlen(p);
	while(e > p && isspace((unsigned char)e[-1]))
		*--e = 0;
	return p;
}

/* <dir>/<cpu>/encodings: every line assembles to its bytes (and to n80's) */
static int
encodings(const char *as, const char *ld, const char *n80, const char *dir,
	const char *cpu, int *checked, int *crossed)
{
	char path[TR_MaxPath], line[512], hex[256], ref[256], err[TR_MaxPath], msg[4096];
	char *insn, *nspell, *bytes, *bar;
	FILE *f;
	int ok = 1, lineno = 0;

	tr_join3(path, sizeof path, dir, "/", cpu);
	tr_join(path, sizeof path, path, "/encodings");
	if(!(f = fopen(path, "r")))
		return 1;
	while(fgets(line, sizeof line, f)) {
		lineno++;
		insn = trim(line);
		if(!*insn || *insn == '#')
			continue;
		if(!(bar = strchr(insn, '|')) || !(nspell = bar + 1, bar = strchr(nspell, '|'))) {
			printf("FAIL: %s:%d: expected 'instruction | n80 | bytes'\n", path, lineno);
			ok = 0;
			continue;
		}
		*strchr(insn, '|') = 0;
		*bar = 0;
		bytes = trim(bar + 1);
		nspell = trim(nspell);
		insn = trim(insn);
		if(!alefbytes(as, ld, cpu, insn, hex, sizeof hex, err)) {
			tr_readfile(err, msg, sizeof msg);
			printf("FAIL: %s: alef-as rejects '%s': %s", cpu, insn, msg);
			ok = 0;
			continue;
		}
		if(strcmp(hex, bytes)) {
			printf("FAIL: %s: '%s' is %s, expected %s\n", cpu, insn, hex, bytes);
			ok = 0;
			continue;
		}
		(*checked)++;
		if(n80 && strcmp(nspell, "-")) {
			if(!n80bytes(n80, cpu, nspell, ref, sizeof ref) || strcmp(ref, hex)) {
				printf("FAIL: %s: '%s' is %s, n80 assembles '%s' as '%s'\n",
					cpu, insn, hex, nspell, ref);
				ok = 0;
				continue;
			}
			(*crossed)++;
		}
	}
	fclose(f);
	return ok;
}

/* <dir>/<cpu>/rejects: alef-as -march=<cpu> refuses each, naming the cpu */
static int
rejects(const char *as, const char *ld, const char *dir, const char *cpu, int *checked)
{
	char path[TR_MaxPath], line[512], hex[256], err[TR_MaxPath], msg[4096];
	char *insn;
	FILE *f;
	int ok = 1;

	tr_join3(path, sizeof path, dir, "/", cpu);
	tr_join(path, sizeof path, path, "/rejects");
	if(!(f = fopen(path, "r")))
		return 1;
	while(fgets(line, sizeof line, f)) {
		insn = trim(line);
		if(!*insn || *insn == '#')
			continue;
		if(alefbytes(as, ld, cpu, insn, hex, sizeof hex, err)) {
			printf("FAIL: %s accepts '%s'\n", cpu, insn);
			ok = 0;
			continue;
		}
		tr_readfile(err, msg, sizeof msg);
		if(!tr_contains(msg, cpu)) {
			printf("FAIL: %s: '%s' rejected without naming the cpu: %s", cpu, insn, msg);
			ok = 0;
			continue;
		}
		(*checked)++;
	}
	fclose(f);
	return ok;
}

/* the value of a `; key: value` header line of `text`, or NULL */
static int
header(const char *text, const char *key, char *val, size_t cap)
{
	const char *p = text, *e;
	size_t klen = strlen(key);

	while(*p == ';') {
		e = strchr(p, '\n');
		if(!e)
			e = p + strlen(p);
		p++;
		while(*p == ' ')
			p++;
		if(!strncmp(p, key, klen) && (p[klen] == ':' || p + klen == e)) {
			p += klen;
			if(*p == ':')
				p++;
			while(*p == ' ')
				p++;
			snprintf(val, cap, "%.*s", (int)(e - p), p);
			return 1;
		}
		p = *e ? e + 1 : e;
	}
	return 0;
}

/* assemble and link <prog> for <cpu>; run it under cpm -m <cpu> */
static int
runprog(const char *as, const char *ld, const char *cpm, const char *cpu, const char *prog)
{
	char obj[TR_MaxPath], bin[TR_MaxPath], out[TR_MaxPath];
	char text[8192], msg[4096], cpuarg[64], val[256], stop[256], output[256];
	char *av[16];
	int rc, exitcode = -1, cpmprog;

	if(!tr_readfile(prog, text, sizeof text)) {
		printf("FAIL: %s: cannot read %s\n", cpu, prog);
		return 0;
	}
	stop[0] = output[0] = 0;
	if(header(text, "expect", val, sizeof val))
		exitcode = (int)strtol(val, NULL, 0);
	header(text, "stop", stop, sizeof stop);
	header(text, "output", output, sizeof output);
	cpmprog = header(text, "cpm", val, sizeof val);
	if(exitcode < 0 && !stop[0]) {
		printf("FAIL: %s: %s has neither '; expect:' nor '; stop:'\n", cpu, prog);
		return 0;
	}
	tr_join(obj, sizeof obj, work, "/r.o");
	tr_join(bin, sizeof bin, work, cpmprog ? "/r.com" : "/r.bin");
	tr_join(out, sizeof out, work, "/r.out");
	snprintf(cpuarg, sizeof cpuarg, "-march=%s", cpu);
	av[0] = (char *)as; av[1] = cpuarg; av[2] = "-o"; av[3] = obj; av[4] = (char *)prog; av[5] = NULL;
	if(tr_run(av, &rc, out) != 0 || rc != 0) {
		tr_readfile(out, msg, sizeof msg);
		printf("FAIL: %s: %s does not assemble: %s", cpu, prog, msg);
		return 0;
	}
	/* cpm -b loads the image at 0; a CP/M program lives at 0x100 */
	av[0] = (char *)ld; av[1] = cpuarg; av[2] = "--format=bin";
	av[3] = cpmprog ? "--org=0x100" : "--org=0";
	av[4] = "-o"; av[5] = bin; av[6] = obj; av[7] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0) {
		printf("FAIL: %s: %s does not link\n", cpu, prog);
		return 0;
	}
	av[0] = (char *)cpm; av[1] = "-m"; av[2] = (char *)cpu;
	if(cpmprog) {
		av[3] = bin; av[4] = NULL;
	}else{
		av[3] = "-b"; av[4] = bin; av[5] = NULL;
	}
	if(tr_run_timeout(av, &rc, out, 20) != 0) {
		printf("FAIL: %s: %s: cpm did not run\n", cpu, prog);
		return 0;
	}
	tr_readfile(out, msg, sizeof msg);
	if(exitcode >= 0 && rc != exitcode) {
		printf("FAIL: %s: %s: exit %d, expected %d\n%s", cpu, prog, rc, exitcode, msg);
		return 0;
	}
	if(stop[0] && !tr_contains(msg, stop)) {
		printf("FAIL: %s: %s: expected the run to stop with '%s'; exit %d\n%s",
			cpu, prog, stop, rc, msg);
		return 0;
	}
	if(output[0] && !tr_contains(msg, output)) {
		printf("FAIL: %s: %s: expected output '%s'\n%s", cpu, prog, output, msg);
		return 0;
	}
	return 1;
}

static int
programs(const char *as, const char *ld, const char *cpm, const char *dir,
	const char *cpu, int *checked)
{
	char path[TR_MaxPath], prog[TR_MaxPath];
	struct dirent **names;
	int i, n, ok = 1;

	tr_join3(path, sizeof path, dir, "/", cpu);
	n = scandir(path, &names, NULL, alphasort);
	for(i = 0; i < n; i++) {
		size_t len = strlen(names[i]->d_name);

		if(len > 2 && !strcmp(names[i]->d_name + len - 2, ".s")) {
			tr_join3(prog, sizeof prog, path, "/", names[i]->d_name);
			if(runprog(as, ld, cpm, cpu, prog))
				(*checked)++;
			else
				ok = 0;
		}
		free(names[i]);
	}
	if(n > 0)
		free(names);
	return ok;
}

/* run argv; 1 when its exit status is `want` and its output has `has` */
static int
expect(char *const av[], int want, const char *has, const char *what)
{
	char out[TR_MaxPath], msg[8192];
	int rc;

	tr_join(out, sizeof out, work, "/cmd.out");
	if(tr_run_timeout(av, &rc, out, 60) != 0) {
		printf("FAIL: %s: did not run\n", what);
		return 0;
	}
	tr_readfile(out, msg, sizeof msg);
	if((want == 0) != (rc == 0) || (has && !tr_contains(msg, has))) {
		printf("FAIL: %s: exit %d, expected %s%s%s\n%s", what, rc,
			want == 0 ? "success" : "failure", has ? " with " : "", has ? has : "", msg);
		return 0;
	}
	return 1;
}

static int
drivertests(const char *alefc, const char *cpm, int *checked)
{
	char src[TR_MaxPath], com[TR_MaxPath], prog[TR_MaxPath];
	char *av[16];
	int ok = 1;

	tr_join(src, sizeof src, work, "/hello.l");
	tr_join(com, sizeof com, work, "/hello.com");
	tr_join(prog, sizeof prog, work, "/hello");
	if(!writefile(src, "#include <alef.h>\nvoid\nmain(void)\n{\n\tprint(\"cpu ok\\n\");\n}\n"))
		return 0;

	/* each processor is its own architecture and product */
	av[0] = (char *)alefc; av[1] = "--print-target-info"; av[2] = "ez80-cpm"; av[3] = NULL;
	ok &= expect(av, 0, "ez80", "--print-target-info ez80-cpm names the ez80");

	av[0] = (char *)alefc; av[1] = "-march=r800"; av[2] = "-o"; av[3] = com; av[4] = src; av[5] = NULL;
	if(expect(av, 0, NULL, "alefc -march=r800")) {
		av[0] = (char *)cpm; av[1] = "-m"; av[2] = "r800"; av[3] = prog; av[4] = NULL;
		ok &= expect(av, 0, "cpu ok", "-march=r800 program under cpm -m r800");
	}else
		ok = 0;

	/* -mcpu= alone selects that processor's architecture */
	av[0] = (char *)alefc; av[1] = "-mcpu=ez80"; av[2] = "-o"; av[3] = com; av[4] = src; av[5] = NULL;
	if(expect(av, 0, NULL, "alefc -mcpu=ez80")) {
		av[0] = (char *)cpm; av[1] = "-m"; av[2] = "ez80"; av[3] = prog; av[4] = NULL;
		ok &= expect(av, 0, "cpu ok", "-mcpu=ez80 program under cpm -m ez80");
	}else
		ok = 0;

	/* never Z80 code labelled as another processor */
	av[0] = (char *)alefc; av[1] = "-march=z80"; av[2] = "-mcpu=r800";
	av[3] = "-o"; av[4] = com; av[5] = src; av[6] = NULL;
	ok &= expect(av, 1, "-march=r800", "-march=z80 -mcpu=r800 points at -march=r800");

	av[0] = (char *)alefc; av[1] = "--target=z80-cpm"; av[2] = "-mcpu=6502";
	av[3] = "-o"; av[4] = com; av[5] = src; av[6] = NULL;
	ok &= expect(av, 1, "unknown cpu '6502'", "alefc rejects an unknown cpu");

	/* the 8080's own backend: the program runs where any Z80 opcode stops it */
	av[0] = (char *)alefc; av[1] = "-march=8080"; av[2] = "-o"; av[3] = com; av[4] = src; av[5] = NULL;
	if(expect(av, 0, NULL, "alefc -march=8080")) {
		av[0] = (char *)cpm; av[1] = "-m"; av[2] = "8080"; av[3] = prog; av[4] = NULL;
		ok &= expect(av, 0, "cpu ok", "-march=8080 program under cpm -m 8080 (strict)");
	}else
		ok = 0;

	*checked += 6;
	return ok;
}

int
main(int argc, char **argv)
{
	const char *as, *ld, *cpm, *alefc, *dir, *n80;
	const char *const *cpus;
	int i, ncpus, failed = 0, checked = 0, crossed = 0;

	if(argc < 6) {
		fprintf(stderr, "usage: %s <alef-as> <alef-ld> <cpm> <alefc> <testdir> [n80] [cpu...]\n", argv[0]);
		return 2;
	}
	as = argv[1];
	ld = argv[2];
	cpm = argv[3];
	alefc = argv[4];
	dir = argv[5];
	n80 = argc > 6 && tr_on_path(argv[6]) ? argv[6] : NULL;
	cpus = allcpus;
	ncpus = (int)(sizeof allcpus / sizeof allcpus[0]);
	if(argc > 7) {
		cpus = (const char *const *)argv + 7;
		ncpus = argc - 7;
	}
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-cpu") != 0)
		return 2;
	for(i = 0; i < ncpus; i++) {
		int before = checked;

		failed |= !encodings(as, ld, n80, dir, cpus[i], &checked, &crossed);
		failed |= !rejects(as, ld, dir, cpus[i], &checked);
		failed |= !programs(as, ld, cpm, dir, cpus[i], &checked);
		printf("%s: %d checks\n", cpus[i], checked - before);
	}
	if(argc <= 7 && !drivertests(alefc, cpm, &checked))
		failed = 1;
	tr_rmtree(work);
	if(failed)
		return 1;
	printf("%d cpu checks passed (encoding, rejection, emulator%s)", checked,
		argc <= 7 ? ", driver" : "");
	if(n80)
		printf(" (%d cross-checked with n80)\n", crossed);
	else
		printf(" (n80 not found: no cross-check; set N80=path)\n");
	return 0;
}
