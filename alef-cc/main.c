/*
 * Ported from Plan9-Archive/alef sys/src/alef/port/main.c: the
 * driver (argument parsing, per-file compile() forking `cpp` and
 * feeding its output to the parser), and the compiler's own
 * diagnostics (fatal/diag/warn/yyerror).
 *
 * Port notes:
 *  - Dropped the "fake mallocs" (gethunk/alloc/malloc/calloc/
 *    realloc/free/mallocz/setmalloctag/setrealloctag): a bump
 *    allocator over sbrk() that never frees, overriding the real
 *    malloc/free/calloc/realloc for speed on Plan 9. It cannot be
 *    ported as-is: this project's runtime layer (libalef/rt/) - via
 *    include/compat/libc.h - already `#define`s malloc/free/calloc/
 *    realloc to p9malloc/p9free/p9calloc/p9realloc (real wrappers
 *    around the system allocator, libalef/rt/common/fmt/malloc.c), so
 *    defining a function literally named `malloc` here would, after
 *    macro expansion, redefine p9malloc itself - colliding with the
 *    real one already linked in. There's no correctness need for a
 *    custom allocator here (this was a performance choice on much
 *    slower Plan 9 hardware/syscalls); plain malloc/free now work
 *    throughout, unchanged.
 *  - Dropped the architecture-name `switch(AOUTL[1])` block and the
 *    `-I/<arch>/include/alef`/IALEF cpp flags it built: Plan9
 *    per-architecture install-path conventions (`/386/include/alef`,
 *    ...) that don't apply here. Once Phase 3 (the standard library)
 *    exists with a real installed location, its include path belongs
 *    here - left as a TODO rather than guessed at.
 *  - Dropped the `-a` (acid) flag's `Binit(&ao, 1, OWRITE)`: acid
 *    support isn't a goal of this port (see the notes on pbt()/
 *    typerec() in decl.c/codegen_c.c). `acid`/`flag['q']` are still
 *    set so the flag remains harmless to pass.
 *  - The default C99 output suffix is ".c"; native object naming is handled
 *    by the driver/backend rather than a machine-dependent frontend macro.
 *    file.
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include "frontend/parl.h"
/* extern, not nothing: real storage now lives in globals.c. */
#define Extern extern
#include "frontend/globl.h"
#include "backend/backend.h"
#include "../isa/isa_target.h"
#include <pthread.h>

int	ac;
char	*av[512];
int	Epp;		/* -E: preprocess only (cpp's output goes to -o / stdout) */

/*
 * Parses a `-std=` value into cver (1989, 1999, 2011, 2017, 2023) and cstrict
 * (1 for the ISO `cNN` spellings, 0 for the `gnuNN` ones).
 */
static int
setcstd(char *s)
{
	char *v;

	if(strncmp(s, "gnu", 3) == 0) {
		cstrict = 0;
		v = s + 3;
	} else if(strncmp(s, "iso9899:", 8) == 0) {
		cstrict = 1;
		v = s + 8;
		if(strcmp(v, "1990") == 0) v = "89";
		else if(strcmp(v, "1999") == 0) v = "99";
		else if(strcmp(v, "2011") == 0) v = "11";
		else if(strcmp(v, "2017") == 0 || strcmp(v, "2018") == 0) v = "17";
		else if(strcmp(v, "2024") == 0) v = "23";
	} else if(s[0] == 'c') {
		cstrict = 1;
		v = s + 1;
	} else
		return 0;
	if(strcmp(v, "89") == 0 || strcmp(v, "90") == 0) cver = 1989;
	else if(strcmp(v, "99") == 0 || strcmp(v, "9x") == 0) cver = 1999;
	else if(strcmp(v, "11") == 0 || strcmp(v, "1x") == 0) cver = 2011;
	else if(strcmp(v, "17") == 0 || strcmp(v, "18") == 0) cver = 2017;
	else if(strcmp(v, "23") == 0 || strcmp(v, "2x") == 0 || strcmp(v, "2y") == 0) cver = 2023;
	else return 0;
	return 1;
}

static void
usage(void)
{
	fprint(2, "usage: %s [-SNwca6] [-std=std] [-g|-g0] [-t target] [-f pic|PIC|pie|PIE] [-f visibility=v] [-f sanitize=mask] [-f sanitize-recover=mask] [-Idir] [-Dname[=def]] [-o file] [-d#] files ...\n", argv0);
	exits("usage");
}

static void
rexit(void)
{
	if(nerr)
		exits("errors");

	exits(0);
}

void main(int, char**);
static void ccmain(int, char**);

/*
 * The compiler walks a function body recursively, one level per statement
 * of a list (statement lists nest one OLIST per statement); macro-heavy C
 * reaches tens of thousands, past the default 8 MB stack.  The work runs
 * on a thread with a large stack instead - reserved, committed as used.
 * It ends the process itself (rexit()).
 */
enum { Ccstack = 1 << 30 };
static int ccargc;
static char **ccargv;

static void*
ccthread(void *a)
{
	USED(a);
	ccmain(ccargc, ccargv);
	return nil;
}

/* a C source (`.c`), not Alef */
static int
iscsource(char *s)
{
	return strlen(s) > 2 && strcmp(s + strlen(s) - 2, ".c") == 0;
}

void
main(int argc, char *argv[])
{
	pthread_attr_t attr;
	pthread_t t;

	ccargc = argc;
	ccargv = argv;
	if(pthread_attr_init(&attr) == 0 && pthread_attr_setstacksize(&attr, Ccstack) == 0 &&
	   pthread_create(&t, &attr, ccthread, nil) == 0) {
		pthread_join(t, nil);
		exits(0);
	}
	ccmain(argc, argv);
}

static void
ccmain(int argc, char *argv[])
{
	Waitmsg *w;
	CompilationContext context;
	char *p, *t, o, *of, *targetname;
	int launched, nproc, native;

	argv0 = argv[0];
	if(argc == 1)
		usage();
	memset(&context, 0, sizeof context);
	context.codegen.debuginfo = 1;

	flag['N'] = 1;		/* optimizer on by default */

	av[ac++] = CPP;

	chks = 1;
	native = 0;
	targetname = "amd64-linux";
	of = 0;
	av[ac++] = "-N";
	/*
	 * -N (above) is Plan 9 cpp's own "don't predefine anything"
	 * flag, carried over verbatim from the original - CPP (this
	 * project's own, real GNU/Clang cpp: see globl.h's #define)
	 * doesn't recognise it the same way, and __GNUC__ stays defined
	 * regardless (confirmed: `cpp -N` still expands it). Real C
	 * source guards its own GNU-only extensions behind exactly this
	 * macro (Lua's llimits.h: __builtin_expect/__attribute__ visi-
	 * bility, both gated `#if defined(__GNUC__)`) precisely so a
	 * non-GNU compiler takes the portable fallback path instead -
	 * this compiler has no support of its own for those extensions,
	 * so telling the truth about not being GNU here is the honest
	 * fix, not a per-extension workaround.  `-U__GNUC__`, rather than
	 * blanket `-undef`, preserves the target macros required by whichever
	 * real libc headers the driver/build configuration selected.
	 */
	av[ac++] = "-U__GNUC__";
	/* identifies this compiler to headers (as __clang__ does clang):
	 * libc/include/tgmath.h keys its __typeof__ path on it */
	av[ac++] = "-D__alefc__=1";
	/*
	 * GCC 15+ cpp implements `__has_extension(c_atomic)` as a real
	 * builtin returning true even after `-U__GNUC__`. Code then picks
	 * `__atomic_load_n` / `__atomic_store_n`, which this frontend does
	 * not provide. Force the portable fallback.
	 * `-Wno-builtin-macro-redefined` keeps cpp quiet about overriding
	 * those builtins (plain `-U`/`-D` alone warns on GCC 15+).
	 */
	av[ac++] = "-Wno-builtin-macro-redefined";
	av[ac++] = "-D__has_extension(x)=0";
	av[ac++] = "-D__has_feature(x)=0";
	/*
	 * Headers (linux/types.h) declare __int128 typedefs only under
	 * __SIZEOF_INT128__: C sources have __int128 (decl.c int128type())
	 * and get it defined below, once the source language is known;
	 * Alef sources do not.
	 */
	av[ac++] = "-U__SIZEOF_INT128__";
	/*
	 * cpp may predefine __PIC__/__PIE__ for its own default code model.
	 * They describe THIS compile's code model instead, set back from
	 * -f pic|PIC|pie|PIE once parsed (compile(), below).
	 */
	av[ac++] = "-U__PIC__";
	av[ac++] = "-U__pic__";
	av[ac++] = "-U__PIE__";
	av[ac++] = "-U__pie__";
	/*
	 * cpp also predefines the ISA-extension macros of the HOST compiler's
	 * own target (a distro GCC built with a newer default -march, or a
	 * CI runner's, defines __FMA__/__AVX__/...). They do not describe
	 * this compiler's target: the x86_64 assembler table has baseline
	 * x86-64 + SSE2 only, so libc's `#if __FMA__` fma.c emitted
	 * vfmadd132sd, which alef-as rejects. Undefine them so sources take
	 * their portable path.
	 */
	{
		static char *isamacros[] = {
			"__SSE3__", "__SSSE3__", "__SSE4_1__", "__SSE4_2__",
			"__SSE4A__", "__POPCNT__", "__LZCNT__", "__ABM__",
			"__BMI__", "__BMI2__", "__TBM__", "__ADX__", "__MOVBE__",
			"__AVX__", "__AVX2__", "__AVXVNNI__", "__AVX512F__",
			"__AVX512CD__", "__AVX512DQ__", "__AVX512BW__",
			"__AVX512VL__", "__FMA__", "__FMA4__", "__XOP__",
			"__F16C__", "__AES__", "__PCLMUL__", "__SHA__",
			"__RDRND__", "__RDSEED__", "__CRC32__",
			/* with FMA, cpp also says fma() is fast: libm's log/
			 * log2/pow then call __builtin_fma, absent here */
			"__FP_FAST_FMA", "__FP_FAST_FMAF", "__FP_FAST_FMAL",
			"__FP_FAST_FMAF32", "__FP_FAST_FMAF64",
			"__FP_FAST_FMAF32x", "__FP_FAST_FMAF64x",
			"__FP_FAST_FMAF128",
		};
		int k;

		for(k = 0; k < (int)(sizeof isamacros / sizeof isamacros[0]); k++)
			av[ac++] = smprint("-U%s", isamacros[k]);
	}
	/*
	 * Pin cpp's own C standard version instead of letting it default
	 * to whatever this system's GCC happens to ship with - real,
	 * confirmed regression: GCC 15 moved its OWN default from gnu17 to
	 * gnu23, and glibc's real headers branch on that (`__STDC_VERSION__`)
	 * in ways this frontend doesn't track yet - `<stdarg.h>` started
	 * expanding `va_start` to `__builtin_c23_va_start` instead of the
	 * `__builtin_va_start` this port already recognised, and
	 * `<string.h>` started redefining `strchr`/`strrchr`/... as a
	 * `_Generic` selection expression (`__glibc_const_generic`, real
	 * C11/C23 syntax this frontend has never implemented) purely to
	 * fake a C++-style const-correct overload - neither is a real
	 * language feature this port's own C99-superset front-end was
	 * ever meant to chase; both go away with an older, explicit
	 * `-std=`. `ALEFC_CSTD`, if set, overrides it - same "whoever
	 * invokes this says, instead of a value guessed/hardcoded here"
	 * convention as `ALEFINC`/`ALEF_SYSINC` just below (a future
	 * system/header set this frontend DOES track for real is one env
	 * var away, no rebuild needed). Left unset, `gnu17` (not `gnu99`,
	 * not bare `c17`): the GNU variant keeps the extensions real
	 * system headers already lean on (`__attribute__`, statement
	 * expressions, ...), and C17 is C11 plus only corrigenda - a fixed
	 * point in time, not "whatever this compiler happened to ship
	 * with", the same reasoning `-U__GNUC__` above already uses for a
	 * different macro.
	 */
	/* `-std=` (given to the driver, forwarded here) beats ALEFC_CSTD. */
	p = getenv("ALEFC_CSTD");
	if(p == nil || *p == 0)
		p = "gnu17";
	{
		int i, j;

		for(i = j = 1; i < argc; i++) {
			if(strncmp(argv[i], "-std=", 5) == 0)
				p = argv[i] + 5;
			else if(strcmp(argv[i], "-E") == 0)
				Epp = 1;
			else if(strcmp(argv[i], "-x") == 0 && i + 1 < argc &&
			        strcmp(argv[i + 1], "assembler-with-cpp") == 0) {
				/* assembly through cpp: a lone ' (`ex af,af'`) is not
				 * a character constant there */
				av[ac++] = argv[i++];
				av[ac++] = argv[i];
			}
			else if(strncmp(argv[i], "-U", 2) == 0 && argv[i][2] != 0)
				av[ac++] = argv[i];
			else if(strcmp(argv[i], "-MD") == 0 || strcmp(argv[i], "-MMD") == 0 ||
			        strcmp(argv[i], "-MP") == 0 || strcmp(argv[i], "-MG") == 0)
				av[ac++] = argv[i];
			else if((strcmp(argv[i], "-include") == 0 || strcmp(argv[i], "-MF") == 0 ||
			         strcmp(argv[i], "-MT") == 0 || strcmp(argv[i], "-MQ") == 0 ||
			         strcmp(argv[i], "-idirafter") == 0) && i + 1 < argc) {
				/* cpp options (dependency output, forced includes) that
				 * the one-letter ARGBEGIN below cannot express. */
				av[ac++] = argv[i++];
				av[ac++] = argv[i];
			}else
				argv[j++] = argv[i];
		}
		argc = j;
		argv[argc] = nil;
	}
	if(!setcstd(p)) {
		fprint(2, "%s: unknown language standard '%s'\n", argv0, p);
		exits("usage");
	}
	if(cver >= 2023)
		fprint(2, "%s: warning: C23 is accepted by the preprocessor only; typeof, nullptr, constexpr, [[attributes]] and __builtin_c23_va_start are not implemented\n", argv0);
	av[ac++] = smprint("-std=%s", p);
	ARGBEGIN{
	case 'I':
	case 'D':
		av[ac++] = argv[0];
		while(*_args && (_args += chartorune(&_argc, _args)))
			;
		break;

	case 'S':
		Sasm++;
		break;

	case 'o':
		of = ARGF();
		if(of == 0)
			usage();
		break;

	case 'w':
		Owarn++;
		break;

	case 'N':
		flag['N'] = 0;
		break;

	case 'c':
		chks = 0;
		break;

	case 'd':
		t = ARGF();
		while(*t) {
			o = *t;
			if(o < 'a' && o > 'z' && o < 'A' && o > 'Z')
				usage();
			flag[(uchar)o]++;
			t++;
		}
		break;
	case 'a':
		acid++;
		flag['q']++;	/* No code generation */
		break;

	case '6':
		/* Selects the target's native Backend (backend.h) instead of the
		 * default C99+cc pipeline (cemit.c).  A `.o` output selects it
		 * too (compile()). */
		native = 1;
		break;
	case 't':
		/* The driver resolves Arch + ABI + Platform once and names the
		 * resulting target here (target/target.h); nothing below infers
		 * a target from an architecture spelling. */
		targetname = ARGF();
		if(targetname == 0 || *targetname == 0)
			usage();
		break;
	case 'g':
		/* -g (explicit, redundant today - DWARF is already the
		 * default) | -g0 (suppress it - see globl.h's own note on
		 * `debuginfo`). Not ARGF(): a bare "-g" must NOT swallow the
		 * next argv (the following source file) the way "-d" does -
		 * only an immediate "0" in this same token belongs to it. */
		if(_args[0] == '0' && _args[1] == 0) {
			context.codegen.debuginfo = 0;
			_args++;
		} else if(_args[0] == 0)
			context.codegen.debuginfo = 1;
		else
			usage();
		break;

	case 'f':
		/* -f stack=ADDR (alefc's -mstack=): bare metal stack top, see the
		 * freestanding build contract.  Freestanding itself is a property
		 * of the -t target's platform. */
		t = ARGF();
		if(t == 0)
			usage();
		if(strcmp(t, "staticlibc") == 0)
			context.codegen.staticlibc = 1;
		else if(strcmp(t, "pic") == 0 || strcmp(t, "PIC") == 0 ||
		        strcmp(t, "pie") == 0 || strcmp(t, "PIE") == 0) {
			/* -fpic/-fPIC/-fpie/-fPIE: lower case is the
			 * "small" model, level 1 */
			context.codegen.pic = t[0] == 'p' ? 1 : 2;
			context.codegen.pie = t[2] == 'e' || t[2] == 'E' ?
				context.codegen.pic : 0;
		}
		else if(strncmp(t, "visibility=", 11) == 0) {
			/* alefc's -fvisibility=: 0 default, 1 hidden,
			 * 2 protected (Obj6Default/...); "internal" is
			 * hidden plus an ABI promise */
			t += 11;
			if(strcmp(t, "default") == 0)
				context.codegen.visibility = 0;
			else if(strcmp(t, "hidden") == 0 || strcmp(t, "internal") == 0)
				context.codegen.visibility = 1;
			else if(strcmp(t, "protected") == 0)
				context.codegen.visibility = 2;
			else
				usage();
		}
		else if(strncmp(t, "sanitize=", 9) == 0)
			/* alefc's -fsanitize=: Sanitize* checks */
		{
			context.codegen.sanitize = strtoul(t + 9, 0, 0);
			/* reports name a column of the original line */
			keepcpplines = context.codegen.sanitize != 0;
		}
		else if(strncmp(t, "sanitize-recover=", 17) == 0)
			context.codegen.sanitizerecover = strtoul(t + 17, 0, 0);
		else if(strncmp(t, "stack=", 6) == 0) {
			context.codegen.stackset = 1;
			context.codegen.stacktop = strtol(t + 6, 0, 0);
		}
		else if(strcmp(t, "nostartfiles") == 0)
			context.codegen.nostartfiles = 1;
		else if(strcmp(t, "speed") == 0)
			/* alefc's -O1/-O2/-O3 */
			context.codegen.speed = 1;
		else if(strncmp(t, "cpu=", 4) == 0)
			/* alefc's -mcpu=: checked against the ISA table below */
			context.codegen.cpu = t + 4;
		else
			usage();
		break;
	default:
		usage();
	}ARGEND

	fmtinstall('T', typeconv);
	fmtinstall('V', typeconv);
	fmtinstall('t', tconv);
	fmtinstall('N', nodeconv);
	fmtinstall('P', protoconv);
	fmtinstall('|', VBconv);
	/* These were originally in "lex.c:/kinit"	*/
	/* but "%L" at least, is used here.		*/
	/* One wonders where Lconv() should be defined	*/
	fmtinstall('L', Lconv);
	fmtinstall('m', Lconv);

	av[ac++] = "-I.";
	/*
	 * ALEFINC, if set, names a directory holding Alef-language
	 * stdlib headers (include/alef/ in this tree - see its own
	 * alef.h) - this project's replacement for the dropped
	 * `-I/<arch>/include/alef`/IALEF architecture-specific flag (see
	 * the port note at the top of this file): there is still no
	 * single "real installed location" this compiler can assume
	 * (Phase 3's standard library isn't installed anywhere yet), so
	 * whatever invokes alefc says where to look, instead of a path
	 * guessed or hardcoded here. bin/alef (this project's own
	 * compile+link driver) sets it relative to its own location;
	 * left unset, `#include <alef.h>` simply isn't found, exactly
	 * like today.
	 */
	p = getenv("ALEFINC");
	if(p && *p)
		av[ac++] = smprint("-I%s", p);
	/*
	 * ALEF_SYSINC names the real libc header root selected by the alefc
	 * build configuration. It is explicit
	 * because cpp's built-in search path describes the bootstrap compiler,
	 * which need not be the libc/ABI targeted by the generated executable.
	 */
	p = getenv("ALEF_SYSINC");
	if(p && *p)
		av[ac++] = smprint("-I%s", p);
	/*
	 * A cross/sysroot build may need cpp's implicit host include search
	 * disabled altogether.  Keep this separate from ALEF_SYSINC: pointing
	 * at /usr/include on a hosted glibc build still needs cpp's compiler and
	 * multiarch include directories, while a hermetic sysroot must not have
	 * stdc-predef.h injected from the host before its first source line.
	 */
	p = getenv("ALEF_NOSTDINC");
	if(p && *p)
		av[ac++] = "-nostdinc";
	else if((p = getenv("ALEFINC")) != nil && *p) {
		/* host headers: include/hostshim (sibling of include/alef) keeps
		 * glibc's <sys/cdefs.h> from erasing __attribute__ */
		char *e = strrchr(p, '/');

		if(e != nil)
			av[ac++] = smprint("-I%.*s/hostshim", (int)(e - p), p);
	}

	getwd(wd, sizeof(wd));
	strcat(wd, "/");

	kinit();
	context.target = target_find(targetname);
	if(context.target == nil)
		fatal("unknown target '%s'", targetname);
	context.target_info = target_data_model(context.target);
	if(context.codegen.cpu) {
		const IsaTarget *isa = target_load(context.target->arch->name);

		if(isa == nil || target_cpu(isa, context.codegen.cpu) == nil)
			fatal("unknown cpu '%s' for %s; available: %s", context.codegen.cpu,
				context.target->arch->name, isa ? target_cpu_names(isa) : "");
	}
	context.backend = native ? backend_select(context.target) : nil;
	typeinit(&context);
	outinit();

	if(argc == 1) {
		context.codegen.csource = iscsource(argv[0]);
		compile(&context, argv[0], of);
		rexit();
	}
	if(of) {
		Owarn++;
		warn(0, "-o ignored");
		Owarn--;
	}
	flag['f']++;

	nproc = 4;
	p = getenv("NPROC");
	if(p)
		nproc = atoi(p);
	if(acid)
		nproc = 1;

	launched = 0;
	while(argc) {
		if(launched < nproc) {
			context.codegen.csource = iscsource(argv[0]);
			switch(fork()) {
			case -1:
				fatal("fork failed: %r");
			case 0:
				compile(&context, argv[0], 0);
				break;
			default:
				launched++;
				argc--;
				argv++;
			}
		}
		if(launched == nproc) {
			launched--;
			w = wait();
			if(w == nil || w->pid < 0)
				fatal("wait: %r");
			if(w->msg[0])
				nerr++;
			free(w);
		}
	}
	while(launched) {
		w = wait();
		if(w != nil) {
			if(w->msg[0])
				nerr++;
			free(w);
		}
		launched--;
	}
	rexit();
}

void
fatal(char *fmt, ...)
{
	char buf[512];
	va_list arg;

	va_start(arg, fmt);
	vseprint(buf, buf+sizeof(buf), fmt, arg);
	va_end(arg);
	fprint(2, "%s: %L (fatal compiler problem) %s\n", argv0, line, buf);
	if(opt('A'))
		abort();
	exits(buf);
}

void
diag(Node *n, char *fmt, ...)
{
	char buf[512];
	long srcline;
	va_list arg;

	srcline = line;
	if(n)
		srcline = n->srcline;

	va_start(arg, fmt);
	vseprint(buf, buf+sizeof(buf), fmt, arg);
	va_end(arg);
	umap(buf);
	fprint(2, "%L %s\n", srcline, buf);
	if(nerr++ > 10) {
		fprint(2, "%L too many errors, giving up\n", line);
		exits("errors");
	}
}

void
warn(Node *n, char *fmt, ...)
{
	char buf[512];
	long srcline;
	va_list arg;

	if(Owarn == 0)
		return;

	srcline = line;
	if(n)
		srcline = n->srcline;

	va_start(arg, fmt);
	vseprint(buf, buf+sizeof(buf), fmt, arg);
	va_end(arg);
	umap(buf);
	fprint(2, "%L warning: %s\n", srcline, buf);
}

void
yyerror(const CompilationContext *context, char *a, ...)
{
	char buf[2048];
	va_list arg;

	if(strcmp(a, "syntax error") == 0) {
		yyerror(context, "syntax error, near symbol '%s'", symbol);
		return;
	}
	va_start(arg, a);
	vseprint(buf, buf+sizeof(buf), a, arg);
	va_end(arg);
	print("%L %s\n", line, buf);
	if(nerr++ > 10) {
		fprint(2, "%L too many errors, giving up\n", line);
		rexit();
	}
}

void
compile(const CompilationContext *context, char *s, char *of)
{
	int fd[2], cpppid;
	long ti[4];
	char *p, sbuf[4096], buf[4096];
	char asmfile[4096], ofile[4096];
	Waitmsg *cppwait;
	CompilationContext unit;

	if(*s != '/') {
		strcpy(sbuf, wd);
		strcat(sbuf, s);
		s = sbuf;
	}
	if(access(s, OREAD) < 0) {
		nerr++;
		fprint(2, "%s: no source file %s\n", argv0, s);
		exits("errors");
	}

	if(opt('f') && acid == 0)
		fprint(2, "%s:\n", s);

	if(pipe(fd) < 0)
		fatal("pipe failed: %r");

	file = strdup(s);
	cmode = iscsource(s);
	if(cmode)
		c_symtab_init();
	else
		c_symtab_fini();
	strcpy(buf, s);
	p = strrchr(buf, '.');
	if(p)
		*p = '\0';
	p = strrchr(buf, '/');
	if(p)
		memmove(buf, p+1, strlen(p+1)+1);

	if(Epp) {
		/* nothing to derive: cpp writes to stdout (or `of`) */
	}
	else if(Sasm) {
		if(of)
			strcpy(asmfile, of);
		else {
			strcpy(asmfile, buf);
			strcat(asmfile, ".s");
		}
		remove(asmfile);
	}
	else if(of)
		strcpy(ofile, of);
	else {
		strcpy(ofile, buf);
		strcat(ofile, ".c");
		remove(ofile);
	}
	/*
	 * This unit's own context: what the output path asks the native
	 * backend for has to be known before code generation (during
	 * yyparse()) runs.
	 */
	unit = *context;
	unit.codegen.source = s;
	if(!Sasm && !Epp) {
		long len;

		len = strlen(ofile);
		unit.codegen.object = len >= 2 && ofile[len-2] == '.' && ofile[len-1] == 'o';
		/* The driver/compiler boundary describes the requested artifact, not
		 * the architecture compiled into this alef-cc.  A relocatable object
		 * therefore selects that build's native backend directly; -6 remains
		 * only as a historical explicit alias for direct invocations. */
		if(unit.codegen.object && unit.backend == nil)
			unit.backend = backend_select(unit.target);
	} else if(unit.backend != nil) {
		/*
		 * `-6 -S`: assembly text for alef-as/alef-ld is relocatable like
		 * an object file: every global and function reference stays
		 * symbolic.  `-S` for the C99 emitter is unaffected.
		 */
		unit.codegen.object = 1;
	}
	context = &unit;

	if(cmode)
		av[ac++] = "-D__SIZEOF_INT128__=16";
	if(context->codegen.pic) {
		av[ac++] = smprint("-D__PIC__=%d", context->codegen.pic);
		av[ac++] = smprint("-D__pic__=%d", context->codegen.pic);
	}
	if(context->codegen.pie) {
		av[ac++] = smprint("-D__PIE__=%d", context->codegen.pie);
		av[ac++] = smprint("-D__pie__=%d", context->codegen.pie);
	}
	av[ac++] = s;
	av[ac] = 0;

	if(Epp) {
		/* -E: hand the whole cpp invocation over; no parse, no output file. */
		if(of) {
			int o = create(of, OWRITE, 0666);

			if(o < 0)
				fatal("cannot create %s: %r", of);
			dup(o, 1);
			close(o);
		}
		exec(CPP, av);
		fatal("exec %s: %r", CPP);
	}

	cpppid = fork();
	switch(cpppid) {
	default:
		close(fd[1]);
		bin = Bfdopen(fd[0], OREAD);
		break;

	case -1:
		fatal("fork cpp failed: %r");

	case 0:
		close(0);
		dup(fd[1], 1);
		close(fd[0]);
		close(fd[1]);
		exec(CPP, av);
		fatal("exec %s: %r", CPP);
	}

	file = s;
	line = 1;
	linehist(s, 0);		/* Push start */
	if(cmode)
		int128init();	/* __int128 & co. (decl.c) */
	yyparse(context);
	Bterm(bin);
	cppwait = waitfor(cpppid);
	if(cppwait == nil || cppwait->msg[0]) {
		if(cppwait != nil)
			free(cppwait);
		nerr++;
	}else
		free(cppwait);

	if(opt('q') == 0 && nerr == 0) {
		if(Sasm)
			sfile(context, asmfile);
		else
			objfile(context, ofile);
	}

	if(opt('T')) {
		print("%8d bytes\n", stats.mem);
		print("%8d nodes\n", stats.nodes);
		print("%8d types\n", stats.types);
		times(ti);
		print("%gu %gs\n", ((float)ti[0])/1000.0, ((float)ti[1])/1000.0);
	}
	c_symtab_fini();
	rexit();
}

int
VBconv(Fmt *f)
{
	char str[128];
	int i, n, t, pc;

	n = va_arg(f->args, int);
	pc = f->nfmt;
	i = 0;
	while(pc < n) {
		t = (pc+8) & ~7;
		if(t <= n) {
			str[i++] = '\t';
			pc = t;
			continue;
		}
		str[i++] = ' ';
		pc++;
	}
	str[i] = 0;
	fmtstrcpy(f, str);
	return 0 /* sizeof(n) */;
}
