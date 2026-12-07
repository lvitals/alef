/*
 * alefc -fPIC -shared: shared objects built by build/alefc-bootstrap and
 * build/alef-ld, then loaded the three ways a real one is - dlopen()ed
 * by this test itself, linked into a program the host `cc` builds, and
 * linked into programs alefc builds (fixed-address and PIE).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/wait.h>

/* dlsym() into a function pointer without an object-to-function cast
 * (the POSIX idiom) */
#define DLFN(var, h, name) (*(void **)&(var) = dlsym((h), (name)))

static int failures = 0;
static char dir[] = "/tmp/test_shared.XXXXXX";

static void
expect(int cond, const char *what)
{
	if(!cond){
		fprintf(stderr, "FAIL: %s\n", what);
		failures++;
	}
}

static const char *
alefc(void)
{
	const char *cc = getenv("ALEFC");

	return cc && *cc ? cc : "build/alefc-bootstrap";
}

static void
put(const char *name, const char *text)
{
	char path[512];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	f = fopen(path, "w");
	if(f == NULL || fputs(text, f) < 0 || fclose(f) != 0)
		expect(0, "write source");
}

/* Runs `cmd` in dir; returns its exit status, its stdout in out[]. */
static int
sh(const char *cmd, char *out, size_t n)
{
	char full[8192];
	FILE *p;
	size_t k;
	int st;

	snprintf(full, sizeof full, "cd %s && LD_LIBRARY_PATH=. %s 2>&1", dir, cmd);
	p = popen(full, "r");
	if(p == NULL)
		return -1;
	k = fread(out, 1, n - 1, p);
	out[k] = 0;
	st = pclose(p);
	return st == -1 || !WIFEXITED(st) ? -1 : WEXITSTATUS(st);
}

/* A library: functions, a static, exported data, a string, a function
 * pointer in data, a libc call and a libc variable (optind). */
static const char *foo =
	"#include <stdio.h>\n"
	"#include <unistd.h>\n"
	"static int calls;\n"
	"int counter = 100;\n"
	"const char *greeting = \"hello from alef\";\n"
	"static int twice(int x){ return 2 * x; }\n"
	"int (*op)(int) = twice;\n"
	"int foo_add(int a, int b){ calls++; return a + b; }\n"
	"int foo_calls(void){ return calls; }\n"
	"int foo_optind(void){ return optind; }\n"
	"void foo_print(const char *s){ printf(\"[foo] %s %d\\n\", s, op(counter)); }\n";

static const char *usefoo =
	"#include <stdio.h>\n"
	"int foo_add(int, int); int foo_calls(void); int foo_optind(void);\n"
	"void foo_print(const char *);\n"
	"extern const char *greeting;\n"
	"int main(void){ printf(\"%d %d\\n\", foo_add(2, 3), foo_add(4, 5));\n"
	"	printf(\"calls=%d optind=%d\\n\", foo_calls(), foo_optind());\n"
	"	foo_print(greeting); return 0; }\n";

static const char *usefoowant = "5 9\ncalls=2 optind=1\n[foo] hello from alef 200\n";

/* Exported data the library itself changes: an executable that copies
 * it (copy relocation) must see the same variable. */
static const char *bar =
	"int level = 1;\n"
	"void bar_bump(void){ level += 10; }\n"
	"int bar_level(void){ return level; }\n";

static const char *usebar =
	"#include <stdio.h>\n"
	"extern int level; void bar_bump(void); int bar_level(void);\n"
	"int main(void){ level = 5; bar_bump();\n"
	"	printf(\"exe sees %d, lib sees %d\\n\", level, bar_level()); return 0; }\n";

/* A symbol the library leaves to whoever loads it. */
static const char *hosted =
	"extern int host_value;\n"
	"int hosted_next(void){ return host_value + 1; }\n";

static const char *usehosted =
	"#include <stdio.h>\n"
	"int host_value = 41; int hosted_next(void);\n"
	"int main(void){ printf(\"%d\\n\", hosted_next()); return 0; }\n";

/* -fvisibility=hidden with the API marked, both attribute placements;
 * and an explicitly hidden symbol under the default visibility. */
static const char *vis =
	"#define API __attribute__((visibility(\"default\")))\n"
	"int internal_helper(int x){ return x * 3; }\n"
	"API int api_lead(int x){ return internal_helper(x) + 1; }\n"
	"int api_trail(int x) __attribute__((visibility(\"default\")));\n"
	"int api_trail(int x){ return x - 1; }\n"
	"API int api_data = 7;\n"
	"int hidden_data = 9;\n";

static const char *vis2 =
	"__attribute__((visibility(\"hidden\"))) int secret(void){ return 1; }\n"
	"int visible(void){ return secret() + 1; }\n";

int
main(void)
{
	char cmd[4096], out[1024], path[512];
	void *h;

	if(mkdtemp(dir) == NULL){
		perror("mkdtemp");
		return 1;
	}
	put("foo.c", foo);
	put("usefoo.c", usefoo);
	put("bar.c", bar);
	put("usebar.c", usebar);
	put("hosted.c", hosted);
	put("usehosted.c", usehosted);

	/* build: -fPIC -shared, -Wl,-soname */
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -Wl,-soname,libfoo.so -o libfoo.so foo.c",
		getcwd(path, sizeof path), alefc());
	expect(sh(cmd, out, sizeof out) == 0, "alefc -fPIC -shared builds libfoo.so");

	/* dlopen/dlsym */
	snprintf(path, sizeof path, "%s/libfoo.so", dir);
	h = dlopen(path, RTLD_NOW);
	expect(h != NULL, "dlopen(libfoo.so)");
	if(h != NULL){
		int (*add)(int, int);
		int *counter = dlsym(h, "counter");
		const char **greeting = dlsym(h, "greeting");

		DLFN(add, h, "foo_add");

		expect(add != NULL && add(20, 22) == 42, "dlsym(foo_add) callable");
		expect(counter != NULL && *counter == 100, "dlsym(counter) reads exported data");
		expect(greeting != NULL && *greeting != NULL &&
			strcmp(*greeting, "hello from alef") == 0,
			"exported pointer relocated (R_X86_64_RELATIVE)");
		expect(dlsym(h, "twice") == NULL, "static function not exported");
		dlclose(h);
	}

	/* consumers */
	expect(sh("cc -o usefoo_cc usefoo.c -L. -lfoo", out, sizeof out) == 0,
		"host cc links against libfoo.so");
	expect(sh("./usefoo_cc", out, sizeof out) == 0 && strcmp(out, usefoowant) == 0,
		"host cc program runs against libfoo.so");
	getcwd(path, sizeof path);
	snprintf(cmd, sizeof cmd, "%s/%s -o usefoo_a usefoo.c -L. -lfoo", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "alefc program links against libfoo.so");
	expect(sh("./usefoo_a", out, sizeof out) == 0 && strcmp(out, usefoowant) == 0,
		"alefc program (fixed address) reads the library's data");
	snprintf(cmd, sizeof cmd, "%s/%s -fPIE -pie -o usefoo_p usefoo.c -L. -lfoo", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0 && sh("./usefoo_p", out, sizeof out) == 0 &&
		strcmp(out, usefoowant) == 0, "alefc PIE program runs against libfoo.so");

	/* copy relocation: executable and library share one variable */
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -o libbar.so bar.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "libbar.so builds");
	expect(sh("cc -o usebar_cc usebar.c -L. -lbar", out, sizeof out) == 0 &&
		sh("./usebar_cc", out, sizeof out) == 0 &&
		strcmp(out, "exe sees 15, lib sees 15\n") == 0,
		"copied variable is the one the library uses (GOT GLOB_DAT)");

	/* undefined in the library, defined by the executable */
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -o libhosted.so hosted.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "library with an undefined symbol builds");
	expect(sh("cc -rdynamic -o usehosted usehosted.c -L. -lhosted", out, sizeof out) == 0 &&
		sh("./usehosted", out, sizeof out) == 0 && strcmp(out, "42\n") == 0,
		"undefined symbol resolved at load time");

	/* visibility */
	put("vis.c", vis);
	put("vis2.c", vis2);
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -fvisibility=hidden -shared -o libvis.so vis.c",
		path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "-fvisibility=hidden library builds");
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -o libvis2.so vis2.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "hidden-attribute library builds");
	{
		char p1[512], p2[512];
		void *h1, *h2;

		snprintf(p1, sizeof p1, "%s/libvis.so", dir);
		snprintf(p2, sizeof p2, "%s/libvis2.so", dir);
		h1 = dlopen(p1, RTLD_NOW);
		h2 = dlopen(p2, RTLD_NOW);
		expect(h1 != NULL && h2 != NULL, "dlopen visibility libraries");
		if(h1 != NULL){
			int (*lead)(int);
			int *data = dlsym(h1, "api_data");

			DLFN(lead, h1, "api_lead");

			expect(lead != NULL && lead(2) == 7, "visibility(\"default\") before: exported");
			expect(dlsym(h1, "api_trail") != NULL, "visibility(\"default\") after: exported");
			expect(data != NULL && *data == 7, "visibility(\"default\") variable exported");
			expect(dlsym(h1, "internal_helper") == NULL && dlsym(h1, "hidden_data") == NULL,
				"-fvisibility=hidden hides the rest");
			dlclose(h1);
		}
		if(h2 != NULL){
			int (*visible)(void);

			DLFN(visible, h2, "visible");

			expect(visible != NULL && visible() == 2, "default visibility exported");
			expect(dlsym(h2, "secret") == NULL, "visibility(\"hidden\") not exported");
			dlclose(h2);
		}
	}

	/* a version script's global:/local: lists (no symbol versions) */
	put("foo.map", "LIBFOO_1.0 {\n  global:\n    foo_add; foo_c*; /* both */\n  local: *;\n};\n");
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -Wl,--version-script=foo.map -o libvs.so foo.c",
		path, alefc());
	expect(sh(cmd, out, sizeof out) == 0 && strstr(out, "version node 'LIBFOO_1.0' ignored") != NULL,
		"version script accepted, version node reported as ignored");
	{
		char p1[512];
		void *h1;

		snprintf(p1, sizeof p1, "%s/libvs.so", dir);
		h1 = dlopen(p1, RTLD_NOW);
		expect(h1 != NULL && dlsym(h1, "foo_add") != NULL && dlsym(h1, "foo_calls") != NULL,
			"version script global: patterns exported");
		expect(h1 != NULL && dlsym(h1, "foo_print") == NULL && dlsym(h1, "counter") == NULL,
			"version script local: * hides the rest");
		if(h1 != NULL)
			dlclose(h1);
	}

	/* lazy binding: a function named but never called need not exist */
	put("lazy.c", "void never_defined(void);\n"
		"void unused(void){ never_defined(); }\n"
		"int lazy_ok(void){ return 7; }\n");
	put("uselazy.c", "#include <stdio.h>\nint lazy_ok(void);\n"
		"int main(void){ printf(\"%d\\n\", lazy_ok()); return 0; }\n");
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -o liblazy.so lazy.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0 &&
		sh("cc -o uselazy uselazy.c -L. -llazy -Wl,--allow-shlib-undefined", out, sizeof out) == 0 &&
		sh("./uselazy", out, sizeof out) == 0 && strcmp(out, "7\n") == 0,
		"unresolved, never-called function: bound lazily");

	/* an alefc executable exporting its own symbols (-rdynamic) */
	snprintf(cmd, sizeof cmd, "%s/%s -fPIE -pie -rdynamic -o usehosted_a usehosted.c -L. -lhosted",
		path, alefc());
	expect(sh(cmd, out, sizeof out) == 0 && sh("./usehosted_a", out, sizeof out) == 0 &&
		strcmp(out, "42\n") == 0, "alefc -rdynamic executable provides the library's symbol");

	/* a shared object depends only on what its link names: zlibVersion,
	 * left undefined without -lz, must not pull libz in as DT_NEEDED
	 * (so RTLD_NOW finds nothing to bind it to) */
	put("noz.c", "const char *zlibVersion(void);\n"
		"const char *zv(void){ return zlibVersion(); }\n");
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -o libnoz.so noz.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "library with a symbol no link-line library defines builds");
	{
		char p1[512];
		void *h1;

		snprintf(p1, sizeof p1, "%s/libnoz.so", dir);
		h1 = dlopen(p1, RTLD_NOW);
		expect(h1 == NULL && strstr(dlerror(), "zlibVersion") != NULL,
			"no DT_NEEDED on a library the link line did not name");
		if(h1 != NULL)
			dlclose(h1);
	}

	/* a constructor in a shared object runs when it is loaded */
	put("ctor.c", "int ready;\n"
		"__attribute__((constructor)) static void setup(void){ ready = 5; }\n");
	snprintf(cmd, sizeof cmd, "%s/%s -shared -o libctor.so ctor.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "library with a constructor builds");
	{
		char p1[512];
		void *h1;
		int *ready;

		snprintf(p1, sizeof p1, "%s/libctor.so", dir);
		h1 = dlopen(p1, RTLD_NOW);
		ready = h1 != NULL ? dlsym(h1, "ready") : NULL;
		expect(ready != NULL && *ready == 5, "constructor ran at dlopen (DT_INIT_ARRAY)");
		if(h1 != NULL)
			dlclose(h1);
	}

	/* function interposition: the library's own call to a default-
	 * visibility function reaches the executable's definition, a
	 * protected one never leaves the library; LD_PRELOAD wins too */
	put("ip.c", "int helper(void){ return 1; }\n"
		"__attribute__((visibility(\"protected\"))) int phelper(void){ return 10; }\n"
		"int api(void){ return helper() + phelper(); }\n");
	put("useip.c", "#include <stdio.h>\nint api(void);\n"
		"int helper(void){ return 2; }\nint phelper(void){ return 20; }\n"
		"int main(void){ printf(\"%d\\n\", api()); return 0; }\n");
	put("useip2.c", "#include <stdio.h>\nint api(void);\n"
		"int main(void){ printf(\"%d\\n\", api()); return 0; }\n");
	put("pre.c", "int helper(void){ return 5; }\n");
	snprintf(cmd, sizeof cmd, "%s/%s -shared -o libip.so ip.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "interposition library builds");
	expect(sh("cc -o useip useip.c -L. -lip", out, sizeof out) == 0 &&
		sh("./useip", out, sizeof out) == 0 && strcmp(out, "12\n") == 0,
		"executable's definition interposes a default function, not a protected one");
	expect(sh("cc -o useip2 useip2.c -L. -lip", out, sizeof out) == 0 &&
		sh("./useip2", out, sizeof out) == 0 && strcmp(out, "11\n") == 0,
		"no interposer: the library's own definitions");
	expect(sh("cc -shared -fPIC -o libpre.so pre.c", out, sizeof out) == 0 &&
		sh("LD_PRELOAD=./libpre.so ./useip2", out, sizeof out) == 0 && strcmp(out, "15\n") == 0,
		"LD_PRELOAD interposes too");

	/* thread-local variables: in a shared object (initial-exec through a
	 * GOT entry ld.so fills, R_X86_64_TPOFF64), per thread, loaded by a
	 * cc program and by dlopen; and one of another module used by an
	 * alefc program */
	put("tlib.c", "__thread int tcount = 100;\nstatic __thread int hidden_t;\n"
		"void tbump(int k){ tcount += k; hidden_t += 2 * k; }\n"
		"int tget(void){ return tcount + hidden_t; }\n");
	put("tuse.c", "#include <stdio.h>\n#include <pthread.h>\n"
		"void tbump(int); int tget(void);\n"
		"static void *run(void *a){ tbump((int)(long)a); return (void*)(long)tget(); }\n"
		"int main(void){ pthread_t t1, t2; void *r1, *r2;\n"
		"	pthread_create(&t1, 0, run, (void*)1); pthread_create(&t2, 0, run, (void*)5);\n"
		"	pthread_join(t1, &r1); pthread_join(t2, &r2); tbump(10);\n"
		"	printf(\"%ld %ld %d\\n\", (long)r1, (long)r2, tget()); return 0; }\n");
	snprintf(cmd, sizeof cmd, "%s/%s -shared -o libtlib.so tlib.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "library with thread-local variables builds");
	expect(sh("cc -o tuse tuse.c -L. -ltlib -pthread", out, sizeof out) == 0 &&
		sh("./tuse", out, sizeof out) == 0 && strcmp(out, "103 115 130\n") == 0,
		"shared object's TLS is per thread");
	{
		char p1[512];
		void *h1;
		void (*bump)(int);
		int (*get)(void);

		snprintf(p1, sizeof p1, "%s/libtlib.so", dir);
		h1 = dlopen(p1, RTLD_NOW);
		expect(h1 != NULL, "dlopen of a library with TLS");
		if(h1 != NULL){
			DLFN(bump, h1, "tbump");
			DLFN(get, h1, "tget");
			if(bump != NULL && get != NULL)
				bump(3);
			expect(get != NULL && get() == 109, "dlopened library's TLS works");
			dlclose(h1);
		}
	}
	put("tdef.c", "__thread int shared_t = 7;\n");
	put("tref.c", "#include <stdio.h>\nextern __thread int shared_t;\n"
		"int main(void){ shared_t += 1; printf(\"%d\\n\", shared_t); return 0; }\n");
	expect(sh("cc -shared -fPIC -o libtg.so tdef.c", out, sizeof out) == 0, "cc library with TLS");
	snprintf(cmd, sizeof cmd, "%s/%s -o tref tref.c -L. -ltg", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0 && sh("./tref", out, sizeof out) == 0 &&
		strcmp(out, "8\n") == 0, "alefc program uses another module's TLS (initial-exec)");
	snprintf(cmd, sizeof cmd, "%s/%s -static -o treft tdef.c tref.c", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0 && sh("./treft", out, sizeof out) == 0 &&
		strcmp(out, "8\n") == 0, "extern TLS in the same static link: relaxed to local-exec");

	/* the same library through assembly text (alef-cc -S, alef-as):
	 * `call helper@PLT` keeps the call interposable */
	snprintf(cmd, sizeof cmd, "ALEFINC=%s/include/alef %s/build/alef-cc-bootstrap -6 -f PIC -S -o ip.s ip.c"
		" && %s/build/alef-as -march=x86_64 -o ip_s.o ip.s && %s/%s -shared -o libip.so ip_s.o",
		path, path, path, path, alefc());
	expect(sh(cmd, out, sizeof out) == 0 && sh("./useip", out, sizeof out) == 0 &&
		strcmp(out, "12\n") == 0, "PIC assembly text round trip keeps interposition");

	/* a shared library written in Alef: tasks and channels through the
	 * Alef runtime, which it finds again by itself (DT_RUNPATH only
	 * because it depends on it; libfoo.so above carries none) */
	put("al.l", "#include <alef.h>\n"
		"int\nsquare(int x)\n{\n\treturn x*x;\n}\n"
		"void\nproducer(chan(int) c, int n)\n{\n\tint k;\n\n"
		"\tfor(k = 1; k <= n; k++)\n\t\tc <-= k;\n\tterminate(nil);\n}\n"
		"int\nsumchan(int n)\n{\n\tchan(int) c;\n\tint i, s;\n\n"
		"\talloc c;\n\ttask producer(c, n);\n\ts = 0;\n"
		"\tfor(i = 0; i < n; i++)\n\t\ts += <-c;\n\treturn s;\n}\n");
	put("useal.c", "#include <stdio.h>\nint square(int); int sumchan(int);\n"
		"int main(void){ printf(\"%d %d\\n\", square(7), sumchan(10)); return 0; }\n");
	snprintf(cmd, sizeof cmd, "%s/%s -shared -o libal.so al.l", path, alefc());
	expect(sh(cmd, out, sizeof out) == 0, "Alef library builds");
	expect(sh("cc -o useal useal.c -L. -lal", out, sizeof out) == 0 &&
		sh("./useal", out, sizeof out) == 0 && strcmp(out, "49 55\n") == 0,
		"cc program uses the Alef library (tasks, channels)");

	/* a static link plus a host shared library (PT_DYNAMIC, Alef's own
	 * libc): the C library's start-up finds the TLS image through the
	 * real _DYNAMIC, not a placeholder */
	put("tlsdyn.c", "#include <stdio.h>\nconst char *zlibVersion(void);\n"
		"__thread int tv = 42;\n"
		"int main(void){ printf(\"tv=%d %d\\n\", tv, zlibVersion() != 0); return 0; }\n");
	if(access("/usr/lib/libz.so.1", R_OK) == 0){
		expect(sh("ln -sf /usr/lib/libz.so.1 libzz.so", out, sizeof out) == 0, "libz link");
		snprintf(cmd, sizeof cmd, "%s/%s -static -o tlsdyn tlsdyn.c ./libzz.so", path, alefc());
		expect(sh(cmd, out, sizeof out) == 0 && sh("./tlsdyn", out, sizeof out) == 0 &&
			strcmp(out, "tv=42 1\n") == 0, "static libc + shared library: TLS initialized");
	}

	/* refusals */
	snprintf(cmd, sizeof cmd, "%s/%s -fno-pic -fno-pie -shared -o libno.so foo.c", path, alefc());
	expect(sh(cmd, out, sizeof out) != 0 && strstr(out, "-fPIE/-fPIC") != NULL,
		"-shared of a non-PIC object refused");
	snprintf(cmd, sizeof cmd, "%s/%s -fPIC -shared -static -o libno.so foo.c", path, alefc());
	expect(sh(cmd, out, sizeof out) != 0 && strstr(out, "always dynamic") != NULL,
		"-shared -static refused");
	put("tls.c", "__thread int t; int get(void){ return t; }\n");
	snprintf(cmd, sizeof cmd, "%s/%s -fPIE -c -o tls.o tls.c && %s/%s -shared -o libtls.so tls.o",
		path, alefc(), path, alefc());
	expect(sh(cmd, out, sizeof out) != 0 && strstr(out, "local-exec") != NULL,
		"local-exec TLS access (-fPIE object) refused in a shared object");

	if(failures == 0){
		snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
		if(system(cmd) != 0)
			fprintf(stderr, "warning: could not remove %s\n", dir);
		printf("0 failures\n");
	}
	return failures != 0;
}
