/* alefc as a drop-in `cc`: the gcc command-line surface that real build
 * systems (make, autotools, CMake) emit must work without editing the build.
 *
 * Usage: run_driver_tests <path-to-alefc>
 */
#include "util.h"
#include "tr_local.h"

#include <limits.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

static char alefc[TR_MaxPath];
static char logpath[TR_MaxPath];
static char logbuf[1 << 16];
static int nchecks, nfail;

static void
ok(const char *name)
{
	nchecks++;
	printf("ok: driver %s\n", name);
}

static void
bad(const char *name)
{
	nchecks++;
	nfail++;
	printf("FAIL: driver %s\n", name);
	if(tr_readfile(logpath, logbuf, sizeof logbuf) > 0)
		printf("%s\n", logbuf);
}

static void
verdict(const char *name, int pass)
{
	if(pass)
		ok(name);
	else
		bad(name);
}

static void
put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if(!f || fputs(text, f) == EOF){
		fprintf(stderr, "run_driver_tests: cannot write %s\n", path);
		exit(2);
	}
	fclose(f);
}

static int
exists(const char *path)
{
	return access(path, F_OK) == 0;
}

/* Run av (NULL-terminated), output to the log. Returns exit status, or -1. */
static int
runv(char *const av[])
{
	int status;

	if(tr_run(av, &status, logpath) != 0)
		return -1;
	return status;
}

/* alefc with up to 31 arguments. */
static int
cc(const char *a0, ...)
{
	char *av[34];
	int n = 0;
	va_list ap;
	const char *a;

	av[n++] = alefc;
	va_start(ap, a0);
	for(a = a0; a && n < 33; a = va_arg(ap, const char *))
		av[n++] = (char*)a;
	va_end(ap);
	av[n] = NULL;
	return runv(av);
}

static int
logcontains(const char *frag)
{
	return tr_readfile(logpath, logbuf, sizeof logbuf) >= 0 && tr_contains(logbuf, frag);
}

/* Run ./prog and return whether its output contains frag. */
static int
runs(const char *prog, const char *frag)
{
	char *av[2];

	av[0] = (char*)prog;
	av[1] = NULL;
	return runv(av) == 0 && logcontains(frag);
}

/* Run ./prog; whether it exited with `status` and printed frag. */
static int
exits(const char *prog, int status, const char *frag)
{
	char *av[2];

	av[0] = (char*)prog;
	av[1] = NULL;
	return runv(av) == status && logcontains(frag);
}

#define ARGS(...) __VA_ARGS__, (const char*)NULL
#define OKCC(name, ...) verdict(name, cc(ARGS(__VA_ARGS__)) == 0)
#define REFUSE(name, frag, ...) verdict(name, cc(ARGS(__VA_ARGS__)) != 0 && logcontains(frag))
#define FAILCC(name, ...) verdict(name, cc(ARGS(__VA_ARGS__)) != 0)

int
main(int argc, char **argv)
{
	char resolved[PATH_MAX], work[TR_MaxPath];
	char *av[8];

	if(argc < 2){
		fprintf(stderr, "usage: %s <path-to-alefc>\n", argv[0]);
		return 2;
	}
	if(realpath(argv[1], resolved) == NULL || !tr_copy(alefc, sizeof alefc, resolved))
		return 2;
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-driver") != 0)
		return 2;
	if(chdir(work) != 0 || !tr_join(logpath, sizeof logpath, work, "/log"))
		return 2;
	unsetenv("ALEFC_FLAGS");

	put("hi.c", "#include <stdio.h>\nint main(void){ printf(\"hi %d\\n\", 42); return 0; }\n");
	put("a.c", "int fa(void){ return 1; }\n");
	put("b.c", "int fb(void){ return 2; }\n");
	put("m.c", "#include <math.h>\n#include <stdio.h>\n"
		"int main(void){ printf(\"%.3f\\n\", sqrt(2.0)); return 0; }\n");
	put("want.c", "#ifndef WANT\n#error WANT missing\n#endif\nint w(void){ return WANT; }\n");
	put("libmain.c", "#include <stdio.h>\nint libfn(void);\n"
		"int main(void){ printf(\"lib %d\\n\", libfn()); return 0; }\n");
	put("libfn.c", "int libfn(void){ return 7; }\n");
	put("bad.c", "int broken(void){ return ; +\n");
	put("meta.c", "#include <stdio.h>\nint main(void){ puts(S); return 0; }\n");
	put("fptr.c", "#include <stdio.h>\n#include <string.h>\n"
		"static int (*cmp)(const char *, const char *, size_t) = strncmp;\n"
		"int main(void){ printf(\"%d %d\\n\", cmp(\"abc\", \"abd\", 2), cmp(\"abc\", \"abd\", 3) < 0); return 0; }\n");

	/* 1. -c without -o -> <base>.o */
	OKCC("-c default object name", "-c", "hi.c");
	verdict("-c wrote hi.o", exists("hi.o") && !exists("a.o"));

	/* 7. several sources with -c */
	OKCC("-c multiple sources", "-c", "a.c", "b.c");
	verdict("-c multiple -> a.o b.o", exists("a.o") && exists("b.o"));
	REFUSE("-o with -c and 2 sources", "multiple sources", "-c", "-o", "x.o", "a.c", "b.c");
	mkdir("sub", 0777);
	put("sub/s.c", "int fs(void){ return 3; }\n");
	OKCC("-c src in subdir -> ./s.o", "-c", "sub/s.c");
	verdict("object lands in the working directory", exists("s.o") && !exists("sub/s.o"));
	OKCC("-c -o dir/x.o", "-c", "-o", "sub/x.o", "hi.c");
	verdict("-c -o sub/x.o", exists("sub/x.o"));

	/* -S: the target's assembly text, nothing assembled or linked; it
	 * reassembles to the very program the source compiles to */
	put("rt.c", "int add(int a, int b){ return a + b; }\n"
		"int main(void){ return add(2, 3); }\n");
	OKCC("-S default name", "-march=z80", "-S", "rt.c");
	verdict("-S wrote rt.s, assembly text", exists("rt.s") && !exists("rt.o") &&
		tr_readfile("rt.s", logbuf, sizeof logbuf) >= 0 && tr_contains(logbuf, ".globl add"));
	OKCC("-S -o dir/x.s", "-march=riscv64", "-S", "-o", "sub/rv.s", "rt.c");
	verdict("-S -o sub/rv.s", exists("sub/rv.s") &&
		tr_readfile("sub/rv.s", logbuf, sizeof logbuf) >= 0 && tr_contains(logbuf, "jalr"));
	OKCC("-S on the host target", "-S", "-o", "host.s", "rt.c");
	verdict("-S host.s is text", tr_readfile("host.s", logbuf, sizeof logbuf) >= 0 &&
		tr_contains(logbuf, ".globl main"));
	REFUSE("-o with -S and 2 sources", "multiple sources", "-S", "-o", "x.s", "a.c", "b.c");
	REFUSE("-S takes sources only", "source inputs only", "-S", "a.o");
	{
		static const char *rtarch[][2] = {
			{"-march=z80", "rt-z80"}, {"-march=8080", "rt-8080"},
			{"-march=z280", "rt-z280"}, {"-march=riscv64", "rt-rv64"},
		};
		char sfile[64], fromc[64], froms[64], name[96];
		size_t k;

		for(k = 0; k < sizeof rtarch / sizeof rtarch[0]; k++) {
			snprintf(sfile, sizeof sfile, "%s.s", rtarch[k][1]);
			snprintf(fromc, sizeof fromc, "%s.c.bin", rtarch[k][1]);
			snprintf(froms, sizeof froms, "%s.s.bin", rtarch[k][1]);
			snprintf(name, sizeof name, "%s -S reassembles to the same binary", rtarch[k][0]);
			verdict(name, cc(ARGS(rtarch[k][0], "-S", "-o", sfile, "rt.c")) == 0 &&
				cc(ARGS(rtarch[k][0], "-static", "-o", fromc, "rt.c")) == 0 &&
				cc(ARGS(rtarch[k][0], "-static", "-o", froms, sfile)) == 0 &&
				tr_file_bytes_equal(fromc, froms));
		}
	}

	/* 2/3. gcc flags that only tune the host compiler are ignored */
	OKCC("ignored gcc flags", "-O2", "-Wall", "-Wextra", "-Werror=implicit", "-pedantic", "-pipe",
		"-fPIC", "-fno-stack-protector", "-fno-common", "-fvisibility=hidden", "-flto",
		"-march=native", "-mtune=generic", "-msse4.2", "-m64", "-pthread", "-std=gnu99",
		"-g", "-ggdb3", "-c", "-o", "flags.o", "hi.c");
	OKCC("ignored link flags", "-o", "hi", "hi.c", "-rdynamic", "-Wl,-z,now",
		"-Wl,--as-needed", "-Wl,-O1", "-Wl,--sort-common", "-Xlinker", "--gc-sections");
	verdict("linked with ignorable -Wl flags runs", runs("./hi", "hi 42"));
	OKCC("-g0", "-g0", "-c", "-o", "g0.o", "hi.c");
	OKCC("-include", "-include", "stdio.h", "-c", "-o", "inc.o", "a.c");
	OKCC("-isystem/-U", "-isystem", ".", "-UFOO", "-c", "-o", "isys.o", "a.c");

	/* PIC/PIE: the code model reaches cpp as __PIC__/__PIE__; cpp's own
	 * default values do not leak */
	put("pic.c", "#include <stdio.h>\n"
		"int main(void){\n"
		"#ifdef __PIC__\nprintf(\"PIC=%d \", __PIC__);\n#endif\n"
		"#ifdef __PIE__\nprintf(\"PIE=%d \", __PIE__);\n#endif\n"
		"printf(\"model\\n\"); return 0; }\n");
	OKCC("no code model given", "-o", "pic", "pic.c");
	verdict("default on amd64 Linux: PIE (__PIC__=2 __PIE__=2)", runs("./pic", "PIC=2 PIE=2 model"));
	OKCC("-fno-pie -no-pie", "-fno-pie", "-no-pie", "-o", "pic", "pic.c");
	verdict("-fno-pie: no __PIC__/__PIE__", runs("./pic", "model") &&
		!logcontains("PIC=") && !logcontains("PIE="));
	REFUSE("-fno-pie with the default PIE link refused", "cannot be linked -pie",
		"-fno-pie", "-o", "pic", "pic.c");
	put("z.c", "int f(void){ return 1; }\n");
	OKCC("-march=z80 has no default PIE", "-march=z80", "-c", "-o", "z.o", "z.c");
	OKCC("-fpic", "-fpic", "-o", "pic", "pic.c");
	verdict("-fpic: __PIC__=1", runs("./pic", "PIC=1 model"));
	OKCC("-fPIE", "-fPIE", "-o", "pic", "pic.c");
	verdict("-fPIE: __PIC__=2 __PIE__=2", runs("./pic", "PIC=2 PIE=2 model"));
	OKCC("-fPIC -fno-pie", "-fPIC", "-fno-pie", "-o", "pic", "pic.c");
	verdict("-fno-pie keeps -fPIC", runs("./pic", "PIC=2 model"));
	OKCC("-fPIE -fno-pie", "-fPIE", "-fno-pie", "-no-pie", "-o", "pic", "pic.c");
	verdict("-fno-pie drops -fPIE", runs("./pic", "model") && !logcontains("PIC="));
	OKCC("-fPIE -pie links", "-fPIE", "-pie", "-o", "pic", "pic.c");
	verdict("-fPIE -pie runs", runs("./pic", "PIC=2 PIE=2 model"));
	OKCC("-Wl,-pie links", "-fPIE", "-Wl,-pie", "-o", "pic", "pic.c");
	verdict("-Wl,-pie runs", runs("./pic", "PIE=2 model"));
	REFUSE("-fno-pie -pie refused", "cannot be linked -pie", "-fno-pie", "-pie", "-o", "pic", "pic.c");
	REFUSE("-static -pie refused", "-static-pie", "-static", "-pie", "-o", "pic", "pic.c");
	OKCC("-fPIE -static-pie links", "-fPIE", "-static-pie", "-o", "pic", "pic.c");
	verdict("-static-pie runs", runs("./pic", "PIC=2 PIE=2 model"));
	REFUSE("-fno-pie -static-pie refused", "cannot be linked -pie", "-fno-pie", "-static-pie", "-o", "pic", "pic.c");
	OKCC("-no-pie", "-no-pie", "-o", "pic", "pic.c");
	verdict("-no-pie is silent", !logcontains("PIE output"));
	OKCC("-fvisibility=hidden", "-fvisibility=hidden", "-c", "-o", "vis.o", "hi.c");
	REFUSE("-fvisibility=bogus refused", "unrecognized visibility", "-fvisibility=bogus", "-c", "hi.c");
	REFUSE("z80 refuses -fPIC", "not supported for z80", "-march=z80", "-fPIC", "-c", "hi.c");
	REFUSE("-ffreestanding refuses -pie", "dynamic loader", "-ffreestanding", "-pie", "-o", "x", "hi.c");

	/* refusals */
	REFUSE("-fno-pic -fno-pie -shared refused", "cannot be linked -shared",
		"-fno-pic", "-fno-pie", "-shared", "-o", "x.so", "hi.c");
	OKCC("-shared defaults to -fPIC", "-shared", "-o", "y.so", "hi.c");
	OKCC("-fPIC -shared", "-fPIC", "-shared", "-o", "x.so", "hi.c");
	REFUSE("-fsanitize=address refused", "sanitizer 'address' is not supported",
		"-fsanitize=address", "-c", "hi.c");
	REFUSE("-fsanitize=address,undefined refused", "sanitizer 'address'",
		"-fsanitize=address,undefined", "-c", "hi.c");
	REFUSE("-fsanitize-trap refused", "fsanitize-trap", "-fsanitize=undefined",
		"-fsanitize-trap=undefined", "-c", "hi.c");
	REFUSE("-m32 refused", "m32", "-m32", "-c", "hi.c");

	/* 6. dependency files */
	OKCC("-MMD -MP -MF", "-MMD", "-MP", "-MF", "dep.d", "-c", "-o", "dep.o", "hi.c");
	{
		char d[1 << 12];

		verdict("-MF contents (target dep.o)", tr_readfile("dep.d", d, sizeof d) > 0 &&
			tr_contains(d, "dep.o:") && tr_contains(d, "hi.c"));
		remove("hi.o");
		OKCC("-MD default .d name", "-MD", "-c", "hi.c");
		verdict("-MD wrote hi.d", tr_readfile("hi.d", d, sizeof d) > 0 && tr_contains(d, "hi.o:"));
	}

	/* 8. introspection */
	verdict("--version", cc(ARGS("--version")) == 0 && logcontains("alefc"));
	verdict("-dumpmachine", cc(ARGS("-dumpmachine")) == 0 &&
		logcontains("x86_64-unknown-linux"));
	/* the resolved target, after every selection flag */
	verdict("-dumpmachine --target=", cc(ARGS("--target=z80-cpm", "-dumpmachine")) == 0 &&
		logcontains("z80-unknown-cpm"));
	verdict("-dumpmachine -ffreestanding",
		cc(ARGS("-dumpmachine", "-ffreestanding")) == 0 &&
		logcontains("x86_64-unknown-elf"));
	/* assembly input: the resolved target's architecture, no -march needed */
	put("seven.s", ".text\n.globl main\nmain:\n\tmov eax,7\n\tret\n");
	OKCC(".s without -march", "-o", "seven", "seven.s");
	{
		char *av[2] = { "./seven", NULL };

		verdict(".s runs", runv(av) == 7);
	}
	/* -x assembler-with-cpp: any name is preprocessed assembly */
	put("eight.asm", "#define V 8\n.text\n.globl main\nmain:\n\tmov eax,V\n\tret\n");
	OKCC("-x assembler-with-cpp", "-o", "eight", "-x", "assembler-with-cpp", "eight.asm");
	{
		char *av[2] = { "./eight", NULL };

		verdict("-x assembler-with-cpp runs", runv(av) == 8);
	}
	REFUSE("-x with an unknown language", "not recognized", "-x", "cobol", "eight.asm");
	verdict("-dumpversion", cc(ARGS("-dumpversion")) == 0 && tr_readfile(logpath, logbuf, sizeof logbuf) > 0);
	verdict("-E to stdout", cc(ARGS("-E", "hi.c")) == 0 && logcontains("int main"));
	{
		char pp[1 << 14];

		verdict("-E -o", cc(ARGS("-E", "-DWANT=3", "want.c", "-o", "want.i")) == 0 &&
			tr_readfile("want.i", pp, sizeof pp) > 0 && tr_contains(pp, "return 3"));
	}
	verdict("-E left the source alone", exists("hi.c"));
	remove("hi.o");
	OKCC("-fsyntax-only ok", "-fsyntax-only", "hi.c");
	verdict("-fsyntax-only wrote nothing", !exists("hi.o"));
	FAILCC("-fsyntax-only reports errors", "-fsyntax-only", "bad.c");

	/* 9. ALEFC_FLAGS */
	FAILCC("WANT missing fails", "-c", "-o", "want.o", "want.c");
	tr_setenv("ALEFC_FLAGS", "-DWANT=5");
	OKCC("ALEFC_FLAGS appended", "-c", "-o", "want.o", "want.c");
	unsetenv("ALEFC_FLAGS");

	/* 4. -l / -L */
	OKCC("-lm resolves", "-o", "m", "m.c", "-lm");
	verdict("-lm program runs", runs("./m", "1.414"));
	OKCC("-lc -ldl -lpthread are no-ops", "-o", "hi2", "hi.c", "-lpthread", "-ldl", "-lc");
	OKCC("build libfn.o", "-c", "-o", "libfn.o", "libfn.c");
	mkdir("libs", 0777);
	av[0] = "ar"; av[1] = "rc"; av[2] = "libs/libt.a"; av[3] = "libfn.o"; av[4] = NULL;
	verdict("build libt.a", runv(av) == 0);
	OKCC("-L dir -l name (after use)", "-o", "lt", "libmain.c", "-Llibs", "-lt");
	verdict("-L/-l archive links and runs", runs("./lt", "lib 7"));
	OKCC("-L separate arg", "-o", "lt2", "libmain.c", "-L", "libs", "-l", "t");
	REFUSE("missing -l reported", "cannot find -lnope", "-o", "x", "hi.c", "-lnope");

	/* alef-ld: address of an imported (host libc) function */
	OKCC("address of an imported function", "-o", "fptr", "fptr.c");
	verdict("function pointer to imported strncmp works", runs("./fptr", "0 1"));

	/* the tool is exec'd without a shell: metacharacters reach the compiler literally */
	OKCC("-D value with $ ` and backslash", "-o", "meta", "-DS=\"a$HOME`x`\\\\n\"", "meta.c");
	verdict("metacharacters not expanded", runs("./meta", "a$HOME`x`\\n"));

	/* -fsanitize=undefined: checks, reports, recovery */
	put("ubs.c", "#include <stdio.h>\n#include <limits.h>\n"
		"volatile int big = INT_MAX, small = INT_MIN, one = 1, sh = 40, neg = -3;\n"
		"volatile long long lbig = LLONG_MAX, l3 = 3;\n"
		"int main(void){\n"
		"\tvolatile int r = 0;\n"
		"\tr = big + 1;\n"				/* 7 */
		"\tr = small - one;\n"			/* 8 */
		"\tr = big * 2;\n"				/* 9 */
		"\tlong long q = lbig * l3;\n"		/* 10 */
		"\tr = -small;\n"				/* 11 */
		"\tr = one << sh;\n"				/* 12 */
		"\tr = neg << 1;\n"				/* 13 */
		"\tr = one << 31;\n"				/* 14 */
		"\tfor(int i = 0; i < 3; i++) r = big + i;\n"	/* 15 */
		"\tunsigned u = 0u - 1u; unsigned char c = 250; c += 10; signed char s = 127; s++;\n"
		"\tint ok = (big / 2) * 2 + (small >> 4) - (one << 30) + (int)(lbig / 4 * 3 > 0);\n"
		"\tprintf(\"done %u %d %d %d\\n\", u, c, s, ok);\n"
		"\t(void)q; (void)r; return 0;\n}\n");
	OKCC("-fsanitize=undefined compiles", "-fsanitize=undefined", "-o", "ubs", "ubs.c");
	verdict("ubsan: program runs to the end", runs("./ubs", "done 4294967295 4 -128 939524095"));
	verdict("ubsan: add overflow",
		logcontains("ubs.c:7:10: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'"));
	verdict("ubsan: sub overflow", logcontains("ubs.c:8:12: runtime error: signed integer overflow: -2147483648 - 1"));
	verdict("ubsan: x*2 is a multiplication", logcontains("ubs.c:9:10: runtime error: signed integer overflow: 2147483647 * 2"));
	verdict("ubsan: 64-bit mul overflow", logcontains("ubs.c:10:21: runtime error: signed integer overflow: 9223372036854775807 * 3 cannot be represented in type 'long long'"));
	verdict("ubsan: negation", logcontains("ubs.c:11:6: runtime error: negation of -2147483648"));
	verdict("ubsan: shift exponent", logcontains("ubs.c:12:10: runtime error: shift exponent 40 is too large for 32-bit type 'int'"));
	verdict("ubsan: shift of negative", logcontains("ubs.c:13:10: runtime error: left shift of negative value -3"));
	verdict("ubsan: shift into sign bit", logcontains("ubs.c:14:10: runtime error: left shift of 1 by 31 places"));
	verdict("ubsan: one report per location",
		tr_contains(logbuf, "ubs.c:15:") && !tr_contains(strstr(logbuf, "ubs.c:15:") + 1, "ubs.c:15:"));
	verdict("ubsan: defined operations are not reported", !logcontains("ubs.c:16:") && !logcontains("ubs.c:17:"));
	OKCC("-fsanitize=signed-integer-overflow only", "-fsanitize=signed-integer-overflow", "-o", "ubs2", "ubs.c");
	verdict("ubsan: unselected checks stay off", runs("./ubs2", "done") && logcontains("ubs.c:7:") &&
		!logcontains("ubs.c:12:"));
	OKCC("-fno-sanitize= removes a check", "-fsanitize=undefined", "-fno-sanitize=shift,alignment",
		"-o", "ubs3", "ubs.c");
	verdict("ubsan: -fno-sanitize=shift", runs("./ubs3", "done") && logcontains("ubs.c:11:") &&
		!logcontains("ubs.c:13:"));
	OKCC("-fsanitize separate compile and link", "-fsanitize=undefined", "-c", "-o", "ubs.o", "ubs.c");
	OKCC("-fsanitize link step", "-fsanitize=undefined", "-o", "ubs4", "ubs.o");
	verdict("ubsan: separately linked program reports", runs("./ubs4", "done") && logcontains("ubs.c:7:"));
	OKCC("-static -fsanitize=undefined", "-static", "-fsanitize=undefined", "-o", "ubs5", "ubs.c");
	verdict("ubsan: static program reports", runs("./ubs5", "done") && logcontains("ubs.c:14:"));

	put("ubdiv.c", "#include <stdio.h>\nvolatile int zero = 0;\n"
		"int main(void){ int r = 7 / zero; printf(\"after %d\\n\", r); return 0; }\n");
	OKCC("-fno-sanitize-recover", "-fsanitize=undefined", "-fno-sanitize-recover=undefined",
		"-o", "ubdiv", "ubdiv.c");
	verdict("ubsan: division by zero stops the program",
		exits("./ubdiv", 1, "ubdiv.c:3:27: runtime error: division by zero") && !logcontains("after"));
	put("ubnull.c", "int *volatile np = 0;\nint main(void){\n\t*np = 1;\n\treturn 0;\n}\n");
	OKCC("-fsanitize=null", "-fsanitize=null", "-fno-sanitize-recover", "-o", "ubnull", "ubnull.c");
	verdict("ubsan: store through null",
		exits("./ubnull", 1, "ubnull.c:3:2: runtime error: store to null pointer of type 'int'"));
	put("ubvla.c", "volatile int n = -1;\nint main(void){\n\tchar a[n];\n\treturn sizeof a == 0;\n}\n");
	OKCC("-fsanitize=vla-bound", "-fsanitize=vla-bound", "-fno-sanitize-recover=all", "-o", "ubvla", "ubvla.c");
	verdict("ubsan: non-positive VLA bound",
		exits("./ubvla", 1, "ubvla.c:3:") &&
		logcontains("runtime error: variable length array bound evaluates to non-positive value -1"));
	/* the rest of -fsanitize=undefined, and columns */
	put("ub2.c", "#include <stdio.h>\n#include <string.h>\n"
		"struct T { int n; char tail[1]; };\n"
		"struct __attribute__((packed)) P { char c; int i; };\n"
		"volatile int idx = 4, zero = 0;\n"
		"volatile double big = 1e10;\n"
		"volatile long long ll = 9223372036854775807LL;\n"
		"int arr[4];\n"
		"int main(void){\n"
		"\tchar buf[16]; _Bool b; unsigned char raw = 2;\n"
		"\tint words[4]; int *mis = (int *)((char *)words + 1);\n"
		"\tstruct T *t = (struct T *)buf;\n"
		"\tstruct P p = {1, 2};\n"
		"\tint i = arr[idx];\n"			/* 14 */
		"\tint *e = &arr[idx];\n"			/* 15 */
		"\t*mis = 1;\n"				/* 16 */
		"\tmemcpy(&b, &raw, 1);\n"
		"\tint bv = b;\n"				/* 18 */
		"\tint c = (int)big;\n"			/* 19 */
		"\tchar *np = 0;\n"
		"\tchar *q = np + idx;\n"			/* 21 */
		"\tint z = __builtin_ctz(zero);\n"		/* 22 */
		"\tt->tail[idx] = 0;\n"			/* 23 */
		"\tint pk = p.i;\n"				/* 24 */
		"\tlong long w = ll + 1;\n"			/* 25 */
		"\tprintf(\"done %d %d\\n\", e == arr + 4, pk); fflush(stdout); (void)i; (void)bv; (void)c; (void)q; (void)z; (void)w;\n"
		"\tif(idx == 4) __builtin_unreachable();\n"	/* 27 */
		"\treturn 0;\n}\n");
	OKCC("-fsanitize=undefined, every check", "-fsanitize=undefined", "-o", "ub2", "ub2.c");
	verdict("ubsan: unreachable ends the program", exits("./ub2", 1, "done 1 2"));
	verdict("ubsan: bounds", logcontains("ub2.c:14:10: runtime error: index 4 out of bounds for type 'int[4]'"));
	verdict("ubsan: &a[n] is valid", !logcontains("ub2.c:15:"));
	verdict("ubsan: alignment", logcontains("ub2.c:16:2: runtime error: store to misaligned address 0x") &&
		logcontains("for type 'int', which requires 4 byte alignment"));
	verdict("ubsan: bool", logcontains("ub2.c:18:11: runtime error: load of value 2, which is not a valid value for type '_Bool'"));
	verdict("ubsan: float-cast-overflow",
		logcontains("ub2.c:19:10: runtime error: 1e+10 is outside the range of representable values of type 'int'"));
	verdict("ubsan: pointer-overflow", logcontains("ub2.c:21:15: runtime error: applying non-zero offset 4 to null pointer"));
	verdict("ubsan: builtin", logcontains("ub2.c:22:10: runtime error: passing zero to ctz(), which is not a valid argument"));
	verdict("ubsan: trailing array is flexible, packed member unaligned", !logcontains("ub2.c:23:") && !logcontains("ub2.c:24:"));
	verdict("ubsan: long long named as written",
		logcontains("ub2.c:25:19: runtime error: signed integer overflow: 9223372036854775807 + 1 cannot be represented in type 'long long'"));
	verdict("ubsan: unreachable", logcontains("ub2.c:27:15: runtime error: execution reached an unreachable program point"));
	put("ubcol.c", "#define ADD(a, b) ((a) + (b))\nvolatile int big = 2147483647;\n"
		"int main(void){\n\tvolatile int r;\n"
		"\tr  =   big   /* c */  +   1;\n"		/* 5 */
		"\tr = ADD(big, 2);\n"				/* 6 */
		"\tr = (big\n\t     + 4);\n"			/* 8 */
		"\treturn 0;\n}\n");
	OKCC("-fsanitize columns", "-fsanitize=undefined", "-o", "ubcol", "ubcol.c");
	verdict("ubsan: column past blanks and comments", runs("./ubcol", "ubcol.c:5:24: runtime error"));
	verdict("ubsan: column omitted inside a macro", logcontains("ubcol.c:6: runtime error"));
	verdict("ubsan: operator on a continuation line", logcontains("ubcol.c:8:7: runtime error"));
	put("pack.c", "#include <stdio.h>\n#include <stddef.h>\n"
		"struct __attribute__((packed)) P { char c; int i; };\n"
		"struct Q { char c; int i; } __attribute__((packed));\n"
		"int main(void){ volatile unsigned char g[4] = {1,1,1,1}; struct P p = {1, 2}; volatile unsigned char h[4] = {1,1,1,1};\n"
		"\tprintf(\"%zu %zu %zu %zu %d %d %d\\n\", sizeof p, offsetof(struct P, i), sizeof(struct Q), offsetof(struct Q, i),\n"
		"\t\tp.i, g[0] + g[1] + g[2] + g[3], h[0] + h[1] + h[2] + h[3]); return 0; }\n");
	OKCC("packed struct", "-o", "pack", "pack.c");
	verdict("packed members at packed offsets", runs("./pack", "5 1 5 1 2 4 4"));
	/* a member of a struct value that is not an lvalue (vix's view.c) */
	put("rdot.c", "#include <stdio.h>\n"
		"typedef struct { int fg, bg, attr; } Style;\n"
		"typedef struct { char data[16]; Style style; long n; } Cell;\n"
		"static Cell blank(int k) { Cell c = {{0}, {1, 2, 3}, 40}; c.n += k; return c; }\n"
		"volatile int t = 1;\n"
		"int main(void){ Cell x, y = blank(0); x.style = blank(1).style;\n"
		"\tlong n = blank(2).n + (t ? blank(3) : y).n; int bg = blank(4).style.bg;\n"
		"\tprintf(\"%d %d %d %ld %d\\n\", x.style.fg, x.style.bg, x.style.attr, n, bg); return 0; }\n");
	OKCC("member of a struct value", "-o", "rdot", "rdot.c");
	verdict("member of a call's / conditional's struct value", runs("./rdot", "1 2 3 85 2"));
	/* 10000 statements in one function: lowered without a stmt() frame each */
	put("many.c", "#include <stdio.h>\nvolatile int one = 1;\n"
		"#define S1 x += one;\n#define S10 S1 S1 S1 S1 S1 S1 S1 S1 S1 S1\n"
		"#define S100 S10 S10 S10 S10 S10 S10 S10 S10 S10 S10\n"
		"#define S1000 S100 S100 S100 S100 S100 S100 S100 S100 S100 S100\n"
		"int main(void){ int x = 0; S1000 S1000 S1000 S1000 S1000 S1000 S1000 S1000 S1000 S1000\n"
		"\tprintf(\"%d\\n\", x); return 0; }\n");
	OKCC("10000 statements in one function", "-o", "many", "many.c");
	verdict("10000 statements run", runs("./many", "10000"));
	verdict("ubsan: UBSAN_OPTIONS=halt_on_error",
		setenv("UBSAN_OPTIONS", "halt_on_error=1:exitcode=9", 1) == 0 &&
		exits("./ubs", 9, "ubs.c:7:") && !logcontains("ubs.c:8:"));
	unsetenv("UBSAN_OPTIONS");

	tr_rmtree(work);
	printf("%d driver checks\n", nchecks);
	return nfail != 0;
}
