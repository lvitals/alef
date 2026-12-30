/* Portable C99 driver for the Alef compiler toolchain. */
#define _POSIX_C_SOURCE 200809L	/* setenv */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <sys/types.h>
#include <sys/wait.h>
#endif

#include "../target/target.h"
#include "../target/compilation_context.h"
#include "tab_runtime.h"
#include "cpus.h"	/* generated: every .tab's .CPU list */

#ifndef ALEF_INCLUDEDIR
#error ALEF_INCLUDEDIR must be supplied by the build system
#endif

enum { MaxArgs = 512, MaxPath = 4096, MaxCommand = 131072 };

/* --help's table: each option's spellings, then what it does. */
static const char *options[][2] = {
	{"--help", "Display this information."},
	{"--version", "Display compiler version information."},
	{"-dumpversion", "Display the version of the compiler."},
	{"-dumpmachine", "Display the compiler's target triple."},
	{"--print-targets", "List the available targets."},
	{"--print-target-info <name>", "Display the details of target <name>."},
	{"--print-prefix", "Display the directory alefc is installed in (its bin/..)."},
	{"", ""},
	{"-E", "Preprocess only; do not compile, assemble or link."},
	{"-fsyntax-only", "Check the syntax only; produce no output."},
	{"-S", "Compile only; write the target's assembly, do not assemble."},
	{"-c", "Compile and assemble, but do not link."},
	{"-o <file>", "Write the output to <file>; a .c suffix emits C99."},
	{"-6", "Use the target's native backend instead of C99."},
	{"-g, -g0", "Emit (or omit) debugging information; -g on a raw image: also <output>.elf, for a debugger."},
	{"-I <dir>", "Add <dir> to the include search path."},
	{"-D <name>[=<val>]", "Define a preprocessor macro."},
	{"-U <name>", "Undefine a preprocessor macro."},
	{"-include <file>", "Include <file> before the source."},
	{"-isystem <dir>", "Add <dir> to the include search path."},
	{"-nostdinc", "Do not search the standard include directories."},
	{"-MD, -MMD", "Write a dependency file while compiling."},
	{"-MF <file>", "Write the dependencies into <file>."},
	{"-MT <target>", "Name the target of the dependency rule."},
	{"-MP", "Add a phony target for each dependency."},
	{"", ""},
	{"--target=<product|triple>", "Generate code for the given target."},
	{"-march=<arch>", "Generate code for architecture <arch>."},
	{"-mcpu=<cpu>", "Generate code for processor <cpu>."},
	{"", "(--print-target-info lists a target's CPUs.)"},
	{"-mabi=<abi>", "Use the <abi> calling convention (bare)."},
	{"--board=<name>", "Use the target and layout of board <name>."},
	{"-ffreestanding", "Assume no operating system or runtime."},
	{"-fstaticlibc", "Use alef's own libc."},
	{"-fPIC, -fpic", "Generate position independent code."},
	{"-fPIE, -fpie", "Generate position independent executable code."},
	{"-fno-pic, -fno-pie", "Generate position dependent code."},
	{"-fvisibility=<vis>", "Set the default symbol visibility."},
	{"-fsanitize=<checks>", "Enable runtime checks."},
	{"", ""},
	{"-static", "Link statically."},
	{"-shared", "Create a shared library."},
	{"-pie", "Create a position independent executable."},
	{"-static-pie", "Create a static position independent executable."},
	{"-no-pie", "Create a position dependent executable."},
	{"-rdynamic", "Export all symbols to the dynamic symbol table."},
	{"-nostdlib", "Do not link the standard libraries."},
	{"-nostartfiles", "Emit no startup code; main() is an ordinary function."},
	{"-Os, -O2", "Z80 family: size (the default; repeated code shared by calls) or speed."},
	{"-s", "Strip the symbol table from the output."},
	{"-e <symbol>", "Use <symbol> as the entry point."},
	{"-L <dir>", "Add <dir> to the library search path."},
	{"-l <lib>", "Link with library <lib>."},
	{"-T <file>, --script=<file>", "Use <file> as the linker script."},
	{"--format=bin", "Write a flat binary image."},
	{"--org=<addr>", "Load the image at address <addr>."},
	{"--limit=<addr>", "The image must end below address <addr>."},
	{"-mstack=<addr>", "Place the initial stack at <addr>."},
	{"-Wl,<options>", "Pass comma-separated <options> on to the linker."},
	{"-Xlinker <arg>", "Pass <arg> on to the linker."},
};

static void
help(FILE *f)
{
	size_t i;

	fprintf(f, "Usage: alefc [options] file...\nOptions:\n");
	for(i = 0; i < sizeof options / sizeof options[0]; i++)
		if(options[i][0][0] || options[i][1][0])	/* {"", ""} separates groups */
			fprintf(f, "  %-27s %s\n", options[i][0], options[i][1]);
		else
			fputc('\n', f);
}

/*
 * `-target=x` for `--target=x`: an unknown option that is one of the
 * table's long options with a dash missing.  Forwarded, alef-cc would
 * read it as some short option of its own (-t "arget=x") and the build
 * would silently go to the default target.
 */
static int
missingdash(const char *arg)
{
	const char *p, *q;
	size_t n;
	size_t i;

	for(i = 0; i < sizeof options / sizeof options[0]; i++)
		for(p = options[i][0]; (p = strstr(p, "--")) != NULL; p = q) {
			/* the name runs up to '=' (kept) or the argument placeholder */
			for(q = p; *q && *q != '=' && *q != ' ' && *q != ','; q++)
				;
			n = (size_t)(q - p) - 1;
			if(*q == '=') {
				if(!strncmp(arg, p + 1, n + 1))
					return 1;
			}else if(!strncmp(arg, p + 1, n) && arg[n] == 0)
				return 1;
		}
	return 0;
}


static void
usage(void)
{
	help(stderr);
	exit(2);
}

/*
 * the table-driven toolchain's "Trabalho paralelo": what the USER
 * asked for on the command line, kept separate from `TabArchInfo`
 * (what a .tab declares) and from `Target` (the implementation's own resolved
 * combination of the two, not needed by this driver at all - it only
 * ever forwards these three strings on to alef-cc/alef-as/alef-ld,
 * never resolves them itself). `mcpu`/`mabi` are pure plumbing today,
 * same as this file's own `march` always was before this struct
 * existed - stored and forwarded, never interpreted or validated:
 * no `.tab` declares a real subtarget/ABI list yet, so there is
 * nothing correct to validate against without guessing ahead of the
 * first real architecture that needs one.
 */
typedef struct {
	const char *march;
	const char *mcpu;
	const char *mabi;
	const char *os;
} TargetSpec;

/*
 * Named products (under products/, e.g. z80-bare.mk) and the Targets they
 * select live in target/target.c, shared with alef-cc.  `--target=z80-bare`
 * etc. select the full environment: Arch, ABI, Platform, capabilities and
 * default image origin.  Prefer these over LLVM triples when the spelling
 * matches.
 */
static const TargetProduct *
findproduct(const char *name)
{
	return target_product_find(name);
}

static int treeroot(char *out, size_t cap, const char *alefinc);

/*
 * Installed toolchain.conf (lib/alef/toolchain.conf). When present, the
 * driver lists/accepts only the targets that install actually shipped.
 * Dev trees without a manifesto keep the built-in product table.
 */
enum { MaxManifestTargets = 32, MaxManifestName = 64 };

static char manifest_targets[MaxManifestTargets][MaxManifestName];
static int nmanifest;
static int manifest_present;	/* 1 = file loaded */
static char manifest_root[MaxPath];	/* directory holding it: the install root */

static int
manifest_has(const char *name)
{
	int i;

	for(i = 0; i < nmanifest; i++)
		if(!strcmp(manifest_targets[i], name))
			return 1;
	return 0;
}

static void
manifest_add_csv(char *csv)
{
	char *p, *q;

	for(p = csv; *p && nmanifest < MaxManifestTargets; ){
		while(*p == ' ' || *p == '\t' || *p == ',')
			p++;
		if(!*p)
			break;
		q = p;
		while(*q && *q != ',' && *q != ' ' && *q != '\t')
			q++;
		if(q > p && (size_t)(q - p) < MaxManifestName){
			memcpy(manifest_targets[nmanifest], p, (size_t)(q - p));
			manifest_targets[nmanifest][q - p] = 0;
			nmanifest++;
		}
		p = q;
	}
}

static int
try_load_manifest(const char *path)
{
	FILE *f;
	char line[512];
	size_t n;

	f = fopen(path, "r");
	if(!f)
		return 0;
	nmanifest = 0;
	while(fgets(line, (int)sizeof line, f)){
		n = strlen(line);
		while(n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = 0;
		if(!strncmp(line, "targets=", 8))
			manifest_add_csv(line + 8);
	}
	fclose(f);
	if(nmanifest == 0)
		return 0;
	manifest_present = 1;
	if(strlen(path) < sizeof manifest_root) {
		strcpy(manifest_root, path);
		if(strrchr(manifest_root, '/'))
			*strrchr(manifest_root, '/') = 0;
		else
			strcpy(manifest_root, ".");
	}
	return 1;
}

/* Join a + b into out; 0 if it would not fit (including NUL). */
static int
pathjoin(char *out, size_t cap, const char *a, const char *b)
{
	size_t na, nb;

	na = strlen(a);
	nb = strlen(b);
	if(na + nb + 1 > cap)
		return 0;
	memcpy(out, a, na);
	memcpy(out + na, b, nb + 1);
	return 1;
}

static void
load_manifest(const char *executable, const char *alefinc)
{
	char path[MaxPath], root[MaxPath], dir[MaxPath], *sep;
	const char *env;

	manifest_present = 0;
	nmanifest = 0;

	env = getenv("ALEF_TOOLCHAIN_CONF");
	if(env && *env && try_load_manifest(env))
		return;
	env = getenv("ALEF_ROOT");
	if(env && *env){
		if(pathjoin(path, sizeof path, env, "/toolchain.conf")
		&& try_load_manifest(path))
			return;
	}
	if(treeroot(root, sizeof root, alefinc)){
		if(pathjoin(path, sizeof path, root, "/toolchain.conf")
		&& try_load_manifest(path))
			return;
	}
	strncpy(dir, executable, sizeof dir - 1);
	dir[sizeof dir - 1] = 0;
	sep = strrchr(dir, '/');
	if(sep){
		*sep = 0;
		if(pathjoin(path, sizeof path, dir, "/../lib/alef/toolchain.conf")
		&& try_load_manifest(path))
			return;
	}
}

static void
list_targets(FILE *fp)
{
	int i;

	if(manifest_present){
		for(i = 0; i < nmanifest; i++)
			fprintf(fp, "%s\n", manifest_targets[i]);
		return;
	}
	for(i = 0; i < target_nproducts(); i++)
		if(target_product(i)->primary)
			fprintf(fp, "%s\n", target_product(i)->name);
}

static void
print_targets(void)
{
	list_targets(stdout);
}

static int
target_available(const char *name)
{
	const TargetProduct *p, *q;
	int i;

	if(!manifest_present)
		return findproduct(name) != NULL;
	if(manifest_has(name))
		return 1;
	p = findproduct(name);
	if(!p)
		return 0;
	for(i = 0; i < target_nproducts(); i++) {
		q = target_product(i);
		if(q->primary && q->target == p->target && manifest_has(q->name))
			return 1;
	}
	return 0;
}

/* The .CPU list of architecture `arch` (empty when it declares none). */
static const TabCpuList *
archcpus(const char *arch)
{
	int i;

	for(i = 0; i < TAB_NCPULISTS; i++)
		if(!strcmp(tab_cpulists[i].arch, arch))
			return &tab_cpulists[i];
	return NULL;
}

static const TabCpu *
findcpu(const TabCpuList *l, const char *name)
{
	int i;

	for(i = 0; l && i < l->ncpus; i++)
		if(!strcmp(l->cpus[i].name, name))
			return &l->cpus[i];
	return NULL;
}

/* "8080 z80 (default) r800 z280" */
static void
printcpus(FILE *f, const TabCpuList *l)
{
	int i;

	for(i = 0; i < l->ncpus; i++)
		fprintf(f, "%s%s%s", i ? " " : "", l->cpus[i].name,
			l->cpus[i].isdefault ? " (default)" : "");
	fprintf(f, "\n");
}

/* The architecture whose .CPU list has `cpu`: what -mcpu= alone selects. */
static const char *
cpuarch(const char *cpu)
{
	int i;

	for(i = 0; i < TAB_NCPULISTS; i++)
		if(findcpu(&tab_cpulists[i], cpu))
			return tab_cpulists[i].arch;
	return NULL;
}

static int
print_target_info(const char *name)
{
	const TargetProduct *product;
	const Target *p;

	product = findproduct(name);
	p = product ? product->target : NULL;
	if(!p || !target_available(name)){
		if(p && manifest_present)
			fprintf(stderr, "alefc: target '%s' is not installed in this toolchain\n", name);
		else
			fprintf(stderr, "alefc: unknown target '%s'\n", name);
		fprintf(stderr, "available targets:\n");
		list_targets(stderr);
		return 2;
	}
	printf("Target:      %s\n", product->name);
	printf("Arch:        %s\n", p->arch->label);
	printf("Platform:    %s\n", p->platform->name);
	printf("Hosted:      %s\n", p->caps.hosted ? "yes" : "no");
	printf("Object:      Obj6\n");
	printf("Output:      %s\n", p->caps.raw_binary ? "raw binary" : "ELF");
	printf("Runtime:     %s\n", p->platform->runtime);
	if(archcpus(p->arch->name) && archcpus(p->arch->name)->ncpus > 0) {
		printf("CPUs:        ");
		printcpus(stdout, archcpus(p->arch->name));
	}
	return 0;
}

static void
unknown_target(const char *name)
{
	if(findproduct(name) && manifest_present && !target_available(name))
		fprintf(stderr, "alefc: target '%s' is not installed in this toolchain\n", name);
	else
		fprintf(stderr, "alefc: unknown target '%s'\n", name);
	fprintf(stderr, "available targets:\n");
	list_targets(stderr);
}

static int suffix(const char *s, const char *ending);

/*
 * Board = machine description over an existing product target + optional
 * memory script. Not a backend. Parsed in-process (self-host: this file
 * is recompiled by alefc -6; no shell text tools).
 */
typedef struct {
	char target[64];
	char script[MaxPath];
	char path[MaxPath];
} BoardSpec;

static int
readable(const char *path)
{
	FILE *f;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	fclose(f);
	return 1;
}

/* ALEFINC=.../include/alef → tree root (.../). */
static int
treeroot(char *out, size_t cap, const char *alefinc)
{
	const char *tail = "/include/alef";
	size_t n, k;

	if(!strcmp(alefinc, "include/alef")) {
		if(cap < 2)
			return 0;
		strcpy(out, ".");
		return 1;
	}
	n = strlen(alefinc);
	k = strlen(tail);
	if(n > k && !strcmp(alefinc + n - k, tail) && n - k + 1 <= cap) {
		memcpy(out, alefinc, n - k);
		out[n - k] = 0;
		return 1;
	}
	return 0;
}

static int
findboardfile(char *out, size_t cap, const char *name,
	const char *alefinc, const char *executable)
{
	char root[MaxPath], dir[MaxPath], *sep;
	const char *env;

	if(strchr(name, '/') || suffix(name, ".board")) {
		if(strlen(name) + 1 > cap)
			return 0;
		strcpy(out, name);
		return readable(out);
	}
	env = getenv("ALEF_BOARDDIR");
	if(env && *env) {
		snprintf(out, cap, "%s/%s.board", env, name);
		if(readable(out))
			return 1;
	}
	env = getenv("ALEF_ROOT");
	if(env && *env) {
		snprintf(out, cap, "%s/machines/%s.board", env, name);
		if(readable(out))
			return 1;
	}
	if(treeroot(root, sizeof root, alefinc)) {
		snprintf(out, cap, "%s/machines/%s.board", root, name);
		if(readable(out))
			return 1;
	}
	strncpy(dir, executable, sizeof dir - 1);
	dir[sizeof dir - 1] = 0;
	sep = strrchr(dir, '/');
	if(sep) {
		*sep = 0;
		snprintf(out, cap, "%s/../machines/%s.board", dir, name);
		if(readable(out))
			return 1;
	}
	snprintf(out, cap, "machines/%s.board", name);
	return readable(out);
}

static int
resolvescript(char *out, size_t cap, const char *script,
	const char *boardpath, const char *alefinc)
{
	char root[MaxPath], bdir[MaxPath], *sep;
	const char *env;

	if(script[0] == '/') {
		if(strlen(script) + 1 > cap)
			return 0;
		strcpy(out, script);
		return readable(out);
	}
	if(readable(script)) {
		if(strlen(script) + 1 > cap)
			return 0;
		strcpy(out, script);
		return 1;
	}
	strncpy(bdir, boardpath, sizeof bdir - 1);
	bdir[sizeof bdir - 1] = 0;
	sep = strrchr(bdir, '/');
	if(sep) {
		*sep = 0;
		snprintf(out, cap, "%s/%s", bdir, script);
		if(readable(out))
			return 1;
		snprintf(out, cap, "%s/../%s", bdir, script);
		if(readable(out))
			return 1;
	}
	env = getenv("ALEF_ROOT");
	if(env && *env) {
		snprintf(out, cap, "%s/%s", env, script);
		if(readable(out))
			return 1;
	}
	if(treeroot(root, sizeof root, alefinc)) {
		snprintf(out, cap, "%s/%s", root, script);
		if(readable(out))
			return 1;
	}
	return 0;
}

static int
loadboard(BoardSpec *b, const char *name,
	const char *alefinc, const char *executable)
{
	FILE *f;
	char line[512], *p, *key, *val;

	memset(b, 0, sizeof *b);
	if(!findboardfile(b->path, sizeof b->path, name, alefinc, executable)) {
		fprintf(stderr, "alefc: board '%s' not found\n", name);
		return 0;
	}
	f = fopen(b->path, "r");
	if(!f) {
		fprintf(stderr, "alefc: cannot open board '%s'\n", b->path);
		return 0;
	}
	while(fgets(line, sizeof line, f)) {
		p = line;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == 0 || *p == '#' || *p == '\n')
			continue;
		key = p;
		while(*p && *p != ' ' && *p != '\t' && *p != '\n')
			p++;
		if(*p)
			*p++ = 0;
		while(*p == ' ' || *p == '\t')
			p++;
		val = p;
		while(*p && *p != '\n' && *p != '#')
			p++;
		*p = 0;
		while(p > val && (p[-1] == ' ' || p[-1] == '\t'))
			*--p = 0;
		if(!strcmp(key, "target")) {
			if(strlen(val) >= sizeof b->target) {
				fclose(f);
				fprintf(stderr, "alefc: board target name too long\n");
				return 0;
			}
			strcpy(b->target, val);
		}else if(!strcmp(key, "script")) {
			if(strlen(val) >= sizeof b->script) {
				fclose(f);
				fprintf(stderr, "alefc: board script path too long\n");
				return 0;
			}
			strcpy(b->script, val);
		}else {
			fclose(f);
			fprintf(stderr, "alefc: board '%s': unknown key '%s'\n", b->path, key);
			return 0;
		}
	}
	fclose(f);
	if(!b->target[0]) {
		fprintf(stderr, "alefc: board '%s': missing 'target'\n", b->path);
		return 0;
	}
	return 1;
}

/*
 * `--target=<arch>-<vendor>-<os>-<abi>` (LLVM/GCC's own convention) -
 * an alternate SPELLING for `-march=/-mcpu=/-mabi=`, not a separate
 * code path: fills the exact same `TargetSpec` fields. `vendor` is
 * parsed and discarded. `os` is kept so freestanding / product
 * inference can map `none`/`elf`/`bare`/`cpm`/`linux`. `abi` (the
 * fourth field) is optional, matching triples like
 * `riscv64-unknown-elf`. Returns 0 on a malformed triple (fewer than
 * 3 dash-separated fields), 1 on success. Mutates `triple` in place.
 */
static int
parsetriple(char *triple, TargetSpec *ts)
{
	char *arch, *vendor, *os, *abi;

	arch = triple;
	vendor = strchr(arch, '-');
	if(!vendor) return 0;
	*vendor++ = 0;
	os = strchr(vendor, '-');
	if(!os) return 0;
	*os++ = 0;
	abi = strchr(os, '-');
	if(abi) *abi++ = 0;

	ts->march = arch;
	ts->os = os;
	ts->mabi = abi;
	return 1;
}

/* LLVM/GCC sometimes say amd64; products and .tab use x86_64. */
static void
normalize_march(TargetSpec *ts)
{
	if(ts->march && !strcmp(ts->march, "amd64"))
		ts->march = "x86_64";
}

/*
 * The primary product naming a parsed triple's target, when one exists:
 * `none`/`bare` → *-bare; `cpm` → *-cpm; `linux`/`gnu` → *-linux.  OS `elf`
 * names a freestanding ELF target without a product, so non-z80 qemu-user
 * ELFs (`riscv64-unknown-elf`) are unchanged.
 */
static const TargetProduct *
infer_product(const TargetSpec *ts)
{
	const Target *t;
	const TargetProduct *p, *fallback = NULL;
	int i;

	if(!ts->march || !ts->os)
		return NULL;
	t = target_resolve(ts->march, ts->os, 0);
	if(!t)
		return NULL;
	for(i = 0; i < target_nproducts(); i++) {
		p = target_product(i);
		if(p->target != t)
			continue;
		if(p->primary)
			return p;
		if(!fallback)
			fallback = p;
	}
	return fallback;
}

static int
suffix(const char *s, const char *ending)
{
	size_t ns = strlen(s), ne = strlen(ending);
	return ns >= ne && strcmp(s + ns - ne, ending) == 0;
}

/* an input to assemble: 0 no, 1 as it is, 2 through the C preprocessor
 * first; by its -x language, else by its extension (.s, .S) */
static int
asmkind(const char *name, const char *lang)
{
	if(lang != NULL)
		return !strcmp(lang, "assembler-with-cpp") ? 2 : !strcmp(lang, "assembler");
	return suffix(name, ".S") ? 2 : suffix(name, ".s");
}

#ifdef _WIN32
static void
append(char *dst, size_t cap, const char *text)
{
	if(strlen(dst) + strlen(text) + 1 >= cap) {
		fprintf(stderr, "alefc: command line too long\n");
		exit(2);
	}
	strcat(dst, text);
}

/* Double quotes are understood by the Windows host command processor. */
static void
arg(char *dst, size_t cap, const char *text)
{
	const char *p;
	append(dst, cap, " \"");
	for(p = text; *p; p++) {
		if(*p == '"')
			append(dst, cap, "\\");
		if(strlen(dst) + 2 >= cap) {
			fprintf(stderr, "alefc: command line too long\n");
			exit(2);
		}
		dst[strlen(dst) + 1] = 0;
		dst[strlen(dst)] = *p;
	}
	append(dst, cap, "\"");
}
#endif

/* Report a tool killed by a signal (a compiler crash): it must not fail
 * silently. POSIX wait status: low seven bits = terminating signal. */
static void
reportsignal(const char *tool, int status)
{
	if(status != -1 && (status & 0x7f) != 0 && (status & 0x7f) != 0x7f) {
		const char *base = strrchr(tool, '/');
		fprintf(stderr, "alefc: %s terminated by signal %d\n",
			base ? base + 1 : tool, status & 0x7f);
	}
}

static int
run(const char *tool, char **args, int nargs)
{
	int i, status;
#ifdef _WIN32
	char command[MaxCommand];

	command[0] = 0;
	arg(command, sizeof command, tool);
	for(i = 0; i < nargs; i++)
		arg(command, sizeof command, args[i]);
	status = system(command);
#else
	/* fork/exec, no shell: arguments reach the tool byte for byte, so
	 * -D values with $ ` \ quotes or spaces need no escaping at all. */
	char *av[MaxArgs + 2];
	pid_t pid;

	if(nargs > MaxArgs) {
		fprintf(stderr, "alefc: too many arguments\n");
		exit(2);
	}
	av[0] = (char*)tool;
	for(i = 0; i < nargs; i++)
		av[i + 1] = args[i];
	av[nargs + 1] = NULL;
	fflush(NULL);
	pid = fork();
	if(pid < 0) {
		perror("alefc: fork");
		return 1;
	}
	if(pid == 0) {
		execvp(tool, av);
		fprintf(stderr, "alefc: cannot execute %s\n", tool);
		_exit(127);
	}
	if(waitpid(pid, &status, 0) < 0)
		return 1;
#endif
	reportsignal(tool, status);
	return status == 0 ? 0 : 1;
}

/*
 * Target runtime archive. Search order:
 *   1. next to the driver (build/ tree)
 *   2. $(ALEFROOT)/targets/<target>/lib/<name>
 *   3. legacy $(ALEFROOT)/lib/z80/<name>
 *   4. <install root>/targets/<target>/lib/<name>, the root being
 *      where load_manifest() found toolchain.conf
 * ALEFROOT = ALEFINC with trailing "/include/alef" removed.
 */
static int
targetlib(char *out, size_t cap, const char *executable, const char *alefinc,
	const char *target, const char *name)
{
	const char *tail = "/include/alef";
	size_t n, k;
	FILE *f;
	char *sep;

	strncpy(out, executable, cap - 1);
	out[cap - 1] = 0;
	sep = strrchr(out, '/');
	if(sep) sep[1] = 0; else out[0] = 0;
	if(strlen(out) + strlen(name) + 1 <= cap) {
		strcat(out, name);
		f = fopen(out, "rb");
		if(f) { fclose(f); return 1; }
	}
	n = strlen(alefinc);
	k = strlen(tail);
	if(n > k && !strcmp(alefinc + n - k, tail)) {
		if(n - k + strlen("/targets/") + strlen(target) + strlen("/lib/") +
		   strlen(name) + 1 <= cap) {
			strncpy(out, alefinc, n - k);
			out[n - k] = 0;
			strcat(out, "/targets/");
			strcat(out, target);
			strcat(out, "/lib/");
			strcat(out, name);
			f = fopen(out, "rb");
			if(f) { fclose(f); return 1; }
		}
		/* Legacy layout: lib/z80/ next to the alef root. */
		if(n - k + strlen("/lib/z80/") + strlen(name) + 1 <= cap) {
			strncpy(out, alefinc, n - k);
			out[n - k] = 0;
			strcat(out, "/lib/z80/");
			strcat(out, name);
			f = fopen(out, "rb");
			if(f) { fclose(f); return 1; }
		}
	}
	if(manifest_present &&
	   snprintf(out, cap, "%s/targets/%s/lib/%s", manifest_root, target, name) < (int)cap &&
	   readable(out))
		return 1;
	return 0;
}

/*
 * The C headers of a cross product (alef/libc for its data model), so C
 * sources for it never see the host's /usr/include. Search order:
 *   1. dirname(exe)/targets/<target>/include   (in-tree: build/targets/…)
 *   2. <alef root>/targets/<target>/include    (installed, from ALEFINC)
 *   3. <manifest root>/targets/<target>/include
 */
static int
targetinclude(char *out, size_t cap, const char *executable, const char *alefinc,
	const char *target)
{
	const char *tail = "/include/alef";
	char dir[MaxPath], probe[MaxPath + 16];
	char *sep;
	size_t n, k;

	strncpy(dir, executable, sizeof dir - 1);
	dir[sizeof dir - 1] = 0;
	sep = strrchr(dir, '/');
	if(sep)
		*sep = 0;
	else
		strcpy(dir, ".");
	if(snprintf(out, cap, "%s/targets/%s/include", dir, target) < (int)cap &&
	   snprintf(probe, sizeof probe, "%s/stdio.h", out) < (int)sizeof probe && readable(probe))
		return 1;
	n = strlen(alefinc);
	k = strlen(tail);
	if(n > k && !strcmp(alefinc + n - k, tail) &&
	   snprintf(out, cap, "%.*s/targets/%s/include", (int)(n - k), alefinc, target) < (int)cap &&
	   snprintf(probe, sizeof probe, "%s/stdio.h", out) < (int)sizeof probe && readable(probe))
		return 1;
	if(manifest_present &&
	   snprintf(out, cap, "%s/targets/%s/include", manifest_root, target) < (int)cap &&
	   snprintf(probe, sizeof probe, "%s/stdio.h", out) < (int)sizeof probe && readable(probe))
		return 1;
	return 0;
}

/*
 * Hosted `-static` needs Alef's own crt1.o + libc.a (+ libposix.a on unix).
 * Directory that holds them, search order:
 *   1. ALEF_LIBCDIR
 *   2. ALEF_ROOT/lib  (ALEF_ROOT = install root, e.g. /usr/lib/alef)
 *   3. treeroot(ALEFINC)/lib  (installed: …/lib/alef/lib)
 *   4. dirname(exe)/../lib/alef/lib  (PREFIX/bin → PREFIX/lib/alef/lib)
 *   5. dirname(exe)/libc/<arch>-unix  (in-tree: build/libc/x86_64-unix)
 *   6. treeroot/build/libc/<arch>-unix
 */
static const char *
libcd_arch(const TargetSpec *ts)
{
	if(ts && ts->march) {
		if(!strcmp(ts->march, "amd64") || !strcmp(ts->march, "x86_64"))
			return "x86_64";
		return ts->march;
	}
	return "x86_64";
}

static int
try_libcd(char *out, size_t cap, const char *dir)
{
	char probe[MaxPath];

	if(!dir || !*dir)
		return 0;
	if(strlen(dir) + 1 > cap)
		return 0;
	if(strlen(dir) + 7 >= sizeof probe)	/* "/libc.a" */
		return 0;
	strcpy(probe, dir);
	strcat(probe, "/libc.a");
	if(!readable(probe))
		return 0;
	strcpy(out, dir);
	return 1;
}

static int
findlibcd(char *out, size_t cap, const char *executable,
	const char *alefinc, const TargetSpec *ts)
{
	char root[MaxPath], dir[MaxPath], cand[MaxPath];
	const char *env, *arch;
	char *sep;

	env = getenv("ALEF_LIBCDIR");
	if(env && *env && try_libcd(out, cap, env))
		return 1;
	env = getenv("ALEF_ROOT");
	if(env && *env && strlen(env) + 5 < sizeof cand) {
		strcpy(cand, env);
		strcat(cand, "/lib");
		if(try_libcd(out, cap, cand))
			return 1;
	}
	if(treeroot(root, sizeof root, alefinc) &&
	   strlen(root) + 5 < sizeof cand) {
		strcpy(cand, root);
		strcat(cand, "/lib");
		if(try_libcd(out, cap, cand))
			return 1;
	}
	strncpy(dir, executable, sizeof dir - 1);
	dir[sizeof dir - 1] = 0;
	sep = strrchr(dir, '/');
	if(sep)
		*sep = 0;
	else
		strcpy(dir, ".");
	if(strlen(dir) + 18 < sizeof cand) {	/* "/../lib/alef/lib" */
		strcpy(cand, dir);
		strcat(cand, "/../lib/alef/lib");
		if(try_libcd(out, cap, cand))
			return 1;
	}
	arch = libcd_arch(ts);
	if(strlen(dir) + strlen(arch) + 12 < sizeof cand) {	/* "/libc/" "-unix" */
		strcpy(cand, dir);
		strcat(cand, "/libc/");
		strcat(cand, arch);
		strcat(cand, "-unix");
		if(try_libcd(out, cap, cand))
			return 1;
	}
	if(treeroot(root, sizeof root, alefinc) &&
	   strlen(root) + strlen(arch) + 18 < sizeof cand) {
		strcpy(cand, root);
		strcat(cand, "/build/libc/");
		strcat(cand, arch);
		strcat(cand, "-unix");
		if(try_libcd(out, cap, cand))
			return 1;
	}
	return 0;
}

static int
linkarg_has(char **args, int n, const char *needle)
{
	int i;

	for(i = 0; i < n; i++)
		if(strstr(args[i], needle))
			return 1;
	return 0;
}

static void
toolpath(char *out, size_t cap, const char *argv0, const char *tool)
{
	const char *a = strrchr(argv0, '/');
	const char *b = strrchr(argv0, '\\');
	const char *sep = a;
	if(b && (!sep || b > sep))
		sep = b;
	size_t n = sep ? (size_t)(sep - argv0 + 1) : 0;
	if(n + strlen(tool) + 1 > cap) {
		fprintf(stderr, "alefc: executable path too long\n");
		exit(2);
	}
	memcpy(out, argv0, n);
	strcpy(out + n, tool);
}

/* --print-prefix: the directory above the one of the executable (PREFIX
 * for PREFIX/bin/alefc), where the libraries installed with it are */
static int
print_prefix(const char *exe)
{
	char path[MaxPath], link[MaxPath], *s;
	ssize_t n;
	int i;

	if(strlen(exe) + 1 > sizeof path) usage();
	strcpy(path, exe);
	/* a symbolic link to alefc: where it points */
	for(i = 0; i < 32 && (n = readlink(path, link, sizeof link - 1)) > 0; i++) {
		link[n] = 0;
		if(link[0] == '/') {
			strcpy(path, link);
			continue;
		}
		s = strrchr(path, '/');
		if(s == NULL || (size_t)(s - path) + 1 + strlen(link) + 1 > sizeof path) break;
		strcpy(s + 1, link);
	}
	/* the "." components out ("/a/./bin" is "/a/bin") */
	while((s = strstr(path, "/./")) != NULL)
		memmove(s, s + 2, strlen(s + 2) + 1);
	for(i = 0; i < 2; i++) {
		s = strrchr(path, '/');
		if(s == NULL) {
			fprintf(stderr, "alefc: cannot tell where %s is installed\n", exe);
			return 1;
		}
		*s = 0;
	}
	printf("%s\n", path[0] ? path : "/");
	return 0;
}

/* Shells normally leave argv[0] as just "alefc" for a PATH lookup.  Resolve
 * that case so installed resources can still be found relative to the actual
 * executable instead of relative to the caller's current directory. */
static void
selfpath(char *out, size_t cap, const char *argv0)
{
	const char *path, *start, *end;
	char candidate[MaxPath];
	size_t n;

	if(strchr(argv0, '/') || strchr(argv0, '\\')) {
		if(argv0[0] == '/') {
			if(strlen(argv0) + 1 > cap) usage();
			strcpy(out, argv0);
		}else {
			if(!getcwd(out, cap)) usage();
			if(strlen(out) + strlen(argv0) + 2 > cap) usage();
			strcat(out, "/");
			strcat(out, argv0);
		}
		return;
	}
	path = getenv("PATH");
	if(path) for(start = path; ; start = end + 1) {
		end = strchr(start, ':');
		n = end ? (size_t)(end - start) : strlen(start);
		if(n == 0)
			snprintf(candidate, sizeof candidate, "./%s", argv0);
		else if(n + strlen(argv0) + 2 < sizeof candidate) {
			memcpy(candidate, start, n);
			candidate[n] = '/';
			strcpy(candidate + n + 1, argv0);
		}else
			candidate[0] = 0;
		if(candidate[0] && access(candidate, X_OK) == 0) {
			if(strlen(candidate) + 1 > cap) usage();
			strcpy(out, candidate);
			return;
		}
		if(!end) break;
	}
	if(strlen(argv0) + 1 > cap) usage();
	strcpy(out, argv0);
}

/*
 * System-cc bootstrap driver is named `alefc-bootstrap` and must look
 * up `alef-cc-bootstrap` next to itself. The self-hosted (and installed)
 * driver is plain `alefc` and looks up plain `alef-cc`.
 */
static int
bootstrap_name(const char *argv0)
{
	const char *suf = "-bootstrap";
	size_t n = strlen(argv0);
	size_t sl = strlen(suf);

	return n >= sl && strcmp(argv0 + (n - sl), suf) == 0;
}


/*
 * gcc command-line compatibility. A build that hardcodes `CC=cc`-style flags
 * must work with `CC=alefc` and only environment changes, so the driver
 * classifies every option: ones with an Alef meaning are honoured, ones that
 * only tune or annotate the host compiler are ignored, and the few that ask
 * for something this toolchain cannot produce are refused by name.
 */
static int
startswith(const char *s, const char *pre)
{
	return strncmp(s, pre, strlen(pre)) == 0;
}

/* -march=/-mcpu=/-mabi= select the Alef *target* only for values it knows;
 * anything else (native, haswell, x86-64-v3, ...) is gcc tuning. */
static int
known_march(const char *v)
{
	return target_arch_find(v) != NULL;	/* x86_64/amd64, riscv64, 8080, z80, z180, ez80, r800, z280 */
}

static int
is_elf(const char *path)
{
	FILE *f;
	unsigned char m[4];
	int ok;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	ok = fread(m, 1, 4, f) == 4 && m[0] == 0x7f && m[1] == 'E' &&
		m[2] == 'L' && m[3] == 'F';
	fclose(f);
	return ok;
}

/*
 * -fsanitize= names: the undefined-behavior checks alef-cc instruments
 * (Sanitize*, target/compilation_context.h).  "undefined" is all of them.
 */
static const struct {
	const char *name;
	unsigned checks;
} sanitizers[] = {
	{ "undefined",			SanitizeUndefined },
	{ "signed-integer-overflow",	SanitizeSignedOverflow },
	{ "integer-divide-by-zero",	SanitizeDivZero },
	{ "shift",			SanitizeShiftExponent | SanitizeShiftBase },
	{ "shift-exponent",		SanitizeShiftExponent },
	{ "shift-base",			SanitizeShiftBase },
	{ "null",			SanitizeNull },
	{ "vla-bound",			SanitizeVlaBound },
	{ "alignment",			SanitizeAlignment },
	{ "bool",			SanitizeBool },
	{ "bounds",			SanitizeBounds },
	{ "float-cast-overflow",	SanitizeFloatCast },
	{ "pointer-overflow",		SanitizePointerOverflow },
	{ "unreachable",		SanitizeUnreachable },
	{ "builtin",			SanitizeBuiltin },
	{ "enum",			SanitizeEnum },
	{ "all",			SanitizeUndefined },	/* -fno-sanitize=all only */
};

/*
 * The checks a comma-separated -fsanitize list names.  A name outside the
 * table is an error when it would enable something (`strict`), and
 * otherwise means nothing to remove (-fno-sanitize=alignment).
 */
static int
sanitizelist(const char *opt, const char *list, int strict, unsigned *checks)
{
	const char *p, *e;
	size_t n, k;

	*checks = 0;
	for(p = list; *p; p = *e ? e + 1 : e) {
		e = strchr(p, ',');
		if(e == NULL)
			e = p + strlen(p);
		n = (size_t)(e - p);
		for(k = 0; k < sizeof sanitizers / sizeof sanitizers[0]; k++)
			if(strlen(sanitizers[k].name) == n && strncmp(sanitizers[k].name, p, n) == 0 &&
			   (!strict || strcmp(sanitizers[k].name, "all") != 0))
				break;
		if(k < sizeof sanitizers / sizeof sanitizers[0])
			*checks |= sanitizers[k].checks;
		else if(strict) {
			fprintf(stderr, "alefc: %s: sanitizer '%.*s' is not supported by this toolchain "
				"(supported: undefined, signed-integer-overflow, integer-divide-by-zero, "
				"shift, shift-exponent, shift-base, null, vla-bound, alignment, bool, bounds, "
				"float-cast-overflow, pointer-overflow, unreachable, builtin, enum)\n", opt, (int)n, p);
			return 0;
		}
	}
	return 1;
}

/* Libraries the Alef libc / host already provides: -lm etc. are no-ops. */
static int
noop_lib(const char *name)
{
	static char *names[] = { "c", "m", "dl", "pthread", "rt", "util", "gcc", "gcc_s", NULL };
	int i;

	for(i = 0; names[i]; i++)
		if(!strcmp(names[i], name))
			return 1;
	return 0;
}

/* `libNAME.so` may be a linker script (glibc's libm.so): fall back to a
 * versioned ELF sibling. Returns 1 with the ELF path in `out`. */
static int
try_shared(char *out, size_t cap, const char *dir, const char *name)
{
	int v;

	if(strlen(dir) + strlen(name) + 16 >= cap)
		return 0;
	snprintf(out, cap, "%s/lib%s.so", dir, name);
	if(is_elf(out))
		return 1;
	for(v = 0; v < 10; v++) {
		snprintf(out, cap, "%s/lib%s.so.%d", dir, name, v);
		if(is_elf(out))
			return 1;
	}
	return 0;
}

static int
try_archive(char *out, size_t cap, const char *dir, const char *name)
{
	if(strlen(dir) + strlen(name) + 8 >= cap)
		return 0;
	snprintf(out, cap, "%s/lib%s.a", dir, name);
	return readable(out);
}

/* Search `dirs` (the -L list, then LIBRARY_PATH, the sysroot and the usual
 * host directories). Static links prefer .a, dynamic links prefer .so.
 * Returns 1 and sets *isshared when `out` names a shared object. */
static int
findlib(char *out, size_t cap, const char *name, char **dirs, int ndirs,
	int preferstatic, int *isshared)
{
	static char *defaults[] = { "/usr/local/lib", "/usr/lib", "/usr/lib64", "/lib",
		"/lib64", "/usr/lib/x86_64-linux-gnu", "/lib/x86_64-linux-gnu", NULL };
	char extra[MaxPath], root[MaxPath];
	const char *env;
	char *tok, *save;
	int i;

	for(i = 0; i < ndirs + 1 + 1 + 7; i++) {
		const char *dir = NULL;

		if(i < ndirs)
			dir = dirs[i];
		else if(i == ndirs) {
			env = getenv("ALEF_ROOT");
			if(env && *env && strlen(env) + 5 < sizeof root) {
				strcpy(root, env);
				strcat(root, "/lib");
				dir = root;
			}
		}else if(i == ndirs + 1) {
			/* LIBRARY_PATH, colon separated: searched as a group */
			env = getenv("LIBRARY_PATH");
			if(env && *env && strlen(env) < sizeof extra) {
				strcpy(extra, env);
				tok = extra;
				while(tok && *tok) {
					save = strchr(tok, ':');
					if(save)
						*save++ = 0;
					if(*tok) {
						if(preferstatic) {
							if(try_archive(out, cap, tok, name)) { *isshared = 0; return 1; }
							if(try_shared(out, cap, tok, name)) { *isshared = 1; return 1; }
						}else{
							if(try_shared(out, cap, tok, name)) { *isshared = 1; return 1; }
							if(try_archive(out, cap, tok, name)) { *isshared = 0; return 1; }
						}
					}
					tok = save;
				}
			}
			continue;
		}else
			dir = defaults[i - ndirs - 2];
		if(!dir || !*dir)
			continue;
		if(preferstatic) {
			if(try_archive(out, cap, dir, name)) { *isshared = 0; return 1; }
			if(try_shared(out, cap, dir, name)) { *isshared = 1; return 1; }
		}else{
			if(try_shared(out, cap, dir, name)) { *isshared = 1; return 1; }
			if(try_archive(out, cap, dir, name)) { *isshared = 0; return 1; }
		}
	}
	return 0;
}

/* `dir/foo.c` -> `foo<ext>` (gcc puts -c/-S output in the working directory). */
static void
outname(char *out, size_t cap, const char *src, const char *ext)
{
	const char *base = strrchr(src, '/');
	char *dot;

	base = base ? base + 1 : src;
	if(strlen(base) + strlen(ext) + 1 > cap) {
		fprintf(stderr, "alefc: file name too long\n");
		exit(2);
	}
	strcpy(out, base);
	dot = strrchr(out, '.');
	if(dot)
		*dot = 0;
	strcat(out, ext);
}

static void
objname(char *out, size_t cap, const char *src)
{
	outname(out, cap, src, ".o");
}

/* `x.o` -> `x.d` (or `<name>.d` when there is no .o suffix). */
static void
depname(char *out, size_t cap, const char *obj)
{
	size_t n = strlen(obj);

	if(n + 3 > cap) {
		fprintf(stderr, "alefc: file name too long\n");
		exit(2);
	}
	strcpy(out, obj);
	if(suffix(out, ".o"))
		out[n - 2] = 0;
	strcat(out, ".d");
}

/*
 * ALEFC_FLAGS: extra options appended to every invocation, for builds that
 * hardcode a variable this driver cannot otherwise reach (e.g. `-static`).
 */
static char **
expandflags(int *argc, char **argv)
{
	const char *env = getenv("ALEFC_FLAGS");
	char *copy, *tok;
	char **out;
	int n = 0, i;

	if(!env || !*env)
		return argv;
	copy = malloc(strlen(env) + 1);
	out = malloc((*argc + strlen(env) / 2 + 2) * sizeof *out);
	if(!copy || !out)
		return argv;
	strcpy(copy, env);
	for(i = 0; i < *argc; i++)
		out[n++] = argv[i];
	for(tok = strtok(copy, " \t\n"); tok; tok = strtok(NULL, " \t\n"))
		out[n++] = tok;
	out[n] = NULL;
	*argc = n;
	return out;
}

/*
 * -Wl,a,b,c / -Xlinker a: the few GNU ld options with an alef-ld meaning are
 * translated; harmless ones are dropped silently; the rest warn once.
 */
typedef struct {
	int pending;	/* 0 none, 1 entry, 2 script, 3 rpath, 4 skip one, 5 soname, 6 version script, 7 defsym */
	int strip;
	int staticlink;
	int pie;	/* 0 unset, 1 -pie, -1 -no-pie */
	int shared;	/* -shared */
	int exportdynamic;	/* -E / --export-dynamic / -rdynamic */
	char *soname;	/* -soname / -h */
	char *versionscript;	/* --version-script */
	char *entry;
	char *script;
	char *rpaths[64];
	int nrpaths;
	char *defsyms[64];	/* --defsym name=value */
	int ndefsyms;
	char *map;	/* -Map=file: alef-ld -m */
} LdState;

static void
ldopt(LdState *st, char *tok)
{
	switch(st->pending) {
	case 1: st->entry = tok; st->pending = 0; return;
	case 2: st->script = tok; st->pending = 0; return;
	case 3:
		if(st->nrpaths < 64)
			st->rpaths[st->nrpaths++] = tok;
		st->pending = 0;
		return;
	case 4: st->pending = 0; return;
	case 5: st->soname = tok; st->pending = 0; return;
	case 6: st->versionscript = tok; st->pending = 0; return;
	case 7:
		if(st->ndefsyms < 64)
			st->defsyms[st->ndefsyms++] = tok;
		st->pending = 0;
		return;
	}
	if(!strcmp(tok, "-s") || !strcmp(tok, "--strip-all"))
		st->strip = 1;
	else if(!strcmp(tok, "-static") || !strcmp(tok, "-Bstatic"))
		st->staticlink = 1;
	else if(!strcmp(tok, "-pie") || !strcmp(tok, "--pie"))
		st->pie = 1;
	else if(!strcmp(tok, "-no-pie") || !strcmp(tok, "--no-pie"))
		st->pie = -1;
	else if(!strcmp(tok, "-e"))
		st->pending = 1;
	else if(startswith(tok, "--entry="))
		st->entry = tok + 8;
	else if(!strcmp(tok, "-T") || !strcmp(tok, "--script"))
		st->pending = 2;
	else if(startswith(tok, "--script="))
		st->script = tok + 9;
	else if(!strcmp(tok, "-rpath") || !strcmp(tok, "-R"))
		st->pending = 3;
	else if(startswith(tok, "-rpath="))
		{ if(st->nrpaths < 64) st->rpaths[st->nrpaths++] = tok + 7; }
	else if(!strcmp(tok, "-soname") || !strcmp(tok, "-h"))
		st->pending = 5;
	else if(startswith(tok, "-soname="))
		st->soname = tok + 8;
	else if(!strcmp(tok, "--defsym"))
		st->pending = 7;
	else if(startswith(tok, "--defsym="))
		{ if(st->ndefsyms < 64) st->defsyms[st->ndefsyms++] = tok + 9; }
	else if(startswith(tok, "-Map="))
		st->map = tok + 5;
	else if(startswith(tok, "--Map="))
		st->map = tok + 6;
	else if(!strcmp(tok, "--version-script"))
		st->pending = 6;
	else if(startswith(tok, "--version-script="))
		st->versionscript = tok + 17;
	else if(!strcmp(tok, "-z") ||
	        !strcmp(tok, "-m") ||
	        !strcmp(tok, "-rpath-link"))
		st->pending = 4;
	else if(!strcmp(tok, "-shared") || !strcmp(tok, "-Bshareable"))
		st->shared = 1;
	else if(!strcmp(tok, "-E") || !strcmp(tok, "--export-dynamic"))
		st->exportdynamic = 1;
	else if(tok[0] == '-' && (tok[1] == 'O' || tok[1] == 'z' ||
	          startswith(tok, "--hash-style=") ||
	          startswith(tok, "--build-id") || !strcmp(tok, "--as-needed") ||
	          !strcmp(tok, "--no-as-needed") || !strcmp(tok, "--sort-common") ||
	          !strcmp(tok, "--gc-sections") || !strcmp(tok, "--no-gc-sections") ||
	          !strcmp(tok, "--no-undefined") || !strcmp(tok, "-Bdynamic") ||
	          !strcmp(tok, "--whole-archive") || !strcmp(tok, "--no-whole-archive")))
		;
	else
		fprintf(stderr, "alefc: warning: ignoring linker option '%s'\n", tok);
}

static void
wlopts(LdState *st, char *arg)
{
	char *copy = malloc(strlen(arg) + 1);
	char *tok, *comma;

	if(!copy)
		return;
	strcpy(copy, arg);
	for(tok = copy; tok; tok = comma) {
		comma = strchr(tok, ',');
		if(comma)
			*comma++ = 0;
		if(*tok)
			ldopt(st, tok);
	}
}

/* One run of the driver: what the command line asked for, then what it
 * became.  main() fills it in stages, each a function below. */
typedef struct Driver Driver;
struct Driver {
	/* the tools and libraries beside this executable, or as the environment says */
	char executable[MaxPath], alefinc[MaxPath];
	char cc[MaxPath], assembler[MaxPath], linker[MaxPath];
	char runtime[MaxPath], runtimestatic[MaxPath], runtimedir[MaxPath];
	char libstd[MaxPath], ubsanlib[MaxPath];

	/* arguments made here: MaxArgs rows of MaxPath bytes, njoined used.
	 * On the heap one by one: `char (*)[MaxPath]` is beyond alefc's own
	 * front end, which compiles this file (make selfhost) */
	char **joined;
	int njoined;

	/* inputs, and the language -x gives each (NULL: by its extension) */
	char *inputs[MaxArgs];
	const char *inlang[MaxArgs], *curlang;
	int ninputs, nlang;
	char *output;

	/* what to do with them */
	int native, compileonly, asmonly, preprocessonly, syntaxonly, dumpmachine;
	int depmode, depP;
	char *depfile, *deptarget;

	/* the target */
	TargetSpec ts;
	const TargetProduct *product;
	const Target *target;
	const BackendInfo *backend;
	int hostarch;
	char *boardname;
	char marcharg[MaxPath + 8], mcpuarg[MaxPath + 8], mabiarg[MaxPath + 8];

	/* the code */
	int freestanding, speed;
	/* code model (-fpic/-fPIC/-fpie/-fPIE: 0 none, 1 small, 2 large);
	 * picexplicit: one was given, or its -fno- */
	int picflag, pieflag, picexplicit;
	/* -fsanitize= checks, and those that continue after a report */
	unsigned sanitize, sanitizerecover;
	int debuglink;		/* -g given: a raw image gets the ELF of a debugger */

	/* the link */
	LdState ld;
	int linkpie;		/* -pie 1, -static-pie 2, -no-pie -1 */
	int defaultpie;		/* hosted amd64 Linux: PIE unless told otherwise */
	int staticlink, staticlibc, stripsyms, nostdlib, nostartfiles;
	char *entrysym, *format, *org, *stack, *script, *limit;
	char scriptbuf[MaxPath];
	char *libdirs[MaxArgs];
	int nlibdirs;
	char *extralibs[MaxArgs];	/* shared libraries */
	int nextralibs;
	char crt1path[MaxPath], libcpath[MaxPath], posixpath[MaxPath];
	int have_crt, have_libc, have_posix;

	/* objects made here: removed at the end unless moved to their place */
	char **temporary;
	char *tempsrc[MaxArgs];	/* the source of each */
	int ntemporary;

	/* argument lists */
	char *ccargs[MaxArgs];		/* every alef-cc run */
	char *asopts[MaxArgs];		/* -Wa,: every alef-as run */
	char *linkargs[MaxArgs];	/* objects and archives, in order */
	char *ldargs[MaxArgs];		/* the alef-ld run */
	int nccargs, nasopts, nlinkargs, nld;
	int failed;
};

/* The questions answered without any input: 1 when one was, with the exit
 * status in *rc. */
static int
answer(Driver *d, int argc, char **argv, int *rc)
{
	int a, do_print_targets = 0;
	const char *print_info_name = NULL;

	*rc = 0;
	for(a = 1; a < argc; a++) {
		if(!strcmp(argv[a], "--help")) {
			help(stdout);
			return 1;
		}
		if(!strcmp(argv[a], "--version")) {
			printf("alefc (Alef native toolchain)\n");
			return 1;
		}
		if(!strcmp(argv[a], "-dumpversion")) {
			printf("0\n");
			return 1;
		}
		if(!strcmp(argv[a], "-dumpmachine"))
			d->dumpmachine = 1;	/* answered once the target is resolved */
	}

	/*
	 * Discovery flags: no inputs, no dlopen — product table / optional
	 * toolchain.conf (self-host recompiles alefc/main.c).
	 */
	for(a = 1; a < argc; a++) {
		if(!strcmp(argv[a], "--print-targets")) {
			do_print_targets = 1;
		}else if(!strcmp(argv[a], "--print-target-info")) {
			if(a + 1 >= argc) {
				fprintf(stderr, "alefc: --print-target-info needs a target name\n");
				fprintf(stderr, "available targets:\n");
				list_targets(stderr);
				*rc = 2;
				return 1;
			}
			print_info_name = argv[a + 1];
		}else if(!strncmp(argv[a], "--print-target-info=", 20)) {
			if(argv[a][20] == 0) {
				fprintf(stderr, "alefc: --print-target-info= needs a target name\n");
				fprintf(stderr, "available targets:\n");
				list_targets(stderr);
				*rc = 2;
				return 1;
			}
			print_info_name = argv[a] + 20;
		}
	}
	if(do_print_targets) {
		print_targets();
		return 1;
	}
	for(a = 1; a < argc; a++)
		if(!strcmp(argv[a], "--print-prefix")) {
			*rc = print_prefix(d->executable);
			return 1;
		}
	if(print_info_name) {
		*rc = print_target_info(print_info_name);
		return 1;
	}
	return 0;
}

/* Where the tools, runtimes and headers are. */
static void
findtools(Driver *d, const char *argv0)
{
	toolpath(d->cc, sizeof d->cc, d->executable,
		bootstrap_name(argv0) ? "alef-cc-bootstrap" : "alef-cc");
	toolpath(d->assembler, sizeof d->assembler, d->executable, "alef-as");
	toolpath(d->linker, sizeof d->linker, d->executable, "alef-ld");
	toolpath(d->runtime, sizeof d->runtime, d->executable, "libalefrt.so");
	toolpath(d->runtimestatic, sizeof d->runtimestatic, d->executable, "libalefrt6.a");
	toolpath(d->libstd, sizeof d->libstd, d->executable, "libalefstd6.a");
	strcpy(d->runtimedir, d->runtime);
	if(strrchr(d->runtimedir, '/'))
		*strrchr(d->runtimedir, '/') = 0;
	else
		strcpy(d->runtimedir, ".");
	if(getenv("ALEF_CC")) strcpy(d->cc, getenv("ALEF_CC"));
	if(getenv("ALEF_AS")) strcpy(d->assembler, getenv("ALEF_AS"));
	if(getenv("ALEF_LD")) strcpy(d->linker, getenv("ALEF_LD"));
	if(getenv("ALEF_LIBSTD")) strcpy(d->libstd, getenv("ALEF_LIBSTD"));
	if(!getenv("ALEFINC") || !*getenv("ALEFINC")) {
		if(strlen(d->alefinc) + 3 > MaxPath) usage();
		strcpy(d->joined[d->njoined], "-I");
		strcat(d->joined[d->njoined], d->alefinc);
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
		/* alef-cc derives include/hostshim from it (host glibc headers) */
		setenv("ALEFINC", d->alefinc, 1);
	}
	/* The build configuration may select any real libc header tree. */
	if(getenv("ALEF_SYSINC") && *getenv("ALEF_SYSINC")) {
		snprintf(d->joined[d->njoined], MaxPath, "-I%s", getenv("ALEF_SYSINC"));
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
	}
}

/* Options of the code made: 1 when arg is one. */
static int
codeoption(Driver *d, char *arg)
{
	unsigned checks;

	if(!strcmp(arg, "-ffreestanding")) {
		d->freestanding = 1;
	}else if(!strcmp(arg, "-fpic") || !strcmp(arg, "-fPIC")) {
		/* the four -fpic/-fPIC/-fpie/-fPIE cancel each
		 * other, last one wins */
		d->picflag = arg[2] == 'p' ? 1 : 2;
		d->pieflag = 0;
		d->picexplicit = 1;
	}else if(!strcmp(arg, "-fpie") || !strcmp(arg, "-fPIE")) {
		d->pieflag = arg[2] == 'p' ? 1 : 2;
		d->picflag = 0;
		d->picexplicit = 1;
	}else if(!strcmp(arg, "-fno-pic") || !strcmp(arg, "-fno-PIC")) {
		d->picflag = 0;
		d->picexplicit = 1;
	}else if(!strcmp(arg, "-fno-pie") || !strcmp(arg, "-fno-PIE")) {
		d->pieflag = 0;
		d->picexplicit = 1;
	}else if(!strncmp(arg, "-fvisibility=", 13)) {
		char *v = arg + 13;

		if(strcmp(v, "default") && strcmp(v, "hidden") &&
		   strcmp(v, "protected") && strcmp(v, "internal")) {
			fprintf(stderr, "alefc: unrecognized visibility value '%s'\n", v);
			exit(2);
		}
		snprintf(d->joined[d->njoined], MaxPath, "visibility=%s", v);
		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
	}else if(startswith(arg, "-fsanitize=")) {
		if(!sanitizelist(arg, arg + 11, 1, &checks))
			exit(2);
		d->sanitize |= checks;
	}else if(startswith(arg, "-fno-sanitize=")) {
		sanitizelist(arg, arg + 14, 0, &checks);
		d->sanitize &= ~checks;
	}else if(!strcmp(arg, "-fsanitize-recover")) {
		d->sanitizerecover = SanitizeUndefined;
	}else if(startswith(arg, "-fsanitize-recover=")) {
		sanitizelist(arg, arg + 19, 0, &checks);
		d->sanitizerecover |= checks;
	}else if(!strcmp(arg, "-fno-sanitize-recover")) {
		d->sanitizerecover = 0;
	}else if(startswith(arg, "-fno-sanitize-recover=")) {
		sanitizelist(arg, arg + 22, 0, &checks);
		d->sanitizerecover &= ~checks;
	}else if(!strcmp(arg, "-fsanitize-minimal-runtime") ||
	          startswith(arg, "-fno-sanitize-trap")) {
		/* the runtime is always the small one; traps are not used */
	}else if(!strcmp(arg, "-m32") ||
	          startswith(arg, "-fsanitize")) {
		fprintf(stderr, "alefc: %s is not supported by this toolchain\n", arg);
		exit(2);
	}else if(startswith(arg, "-g") && arg[2] != '-') {
		d->ccargs[d->nccargs++] = strcmp(arg, "-g0") ? "-g" : "-g0";
		d->debuglink = strcmp(arg, "-g0") != 0;
	}else if(!strcmp(arg, "-O1") || !strcmp(arg, "-O2") || !strcmp(arg, "-O3") ||
	         !strcmp(arg, "-O") || !strcmp(arg, "-Ofast")) {
		d->speed = 1;	/* speed over size; -Os, -Oz, -O0: size */
	}else if(!strcmp(arg, "-Os") || !strcmp(arg, "-Oz") || !strcmp(arg, "-O0")) {
		d->speed = 0;
	}else
		return 0;
	return 1;
}

/* Which target: 1 when arg is one. */
static int
targetoption(Driver *d, char *arg)
{
	if(!strncmp(arg, "--board=", 8)) {
		d->boardname = arg + 8;
	}else if(!strncmp(arg, "-march=", 7)) {
		if(known_march(arg + 7))	/* else: gcc tuning (native, ...) */
			d->ts.march = arg + 7;
	}else if(!strncmp(arg, "-mcpu=", 6)) {
		d->ts.mcpu = arg + 6;	/* checked once the target is known */
		if(findproduct(arg + 6)) {
			/* a product is not a CPU: ignoring it used to
			 * silently build for the host instead */
			fprintf(stderr, "alefc: '%s' is a target, not a CPU; "
				"use --target=%s\n", arg + 6, arg + 6);
			exit(2);
		}
	}else if(!strncmp(arg, "-mabi=", 6)) {
		if(!strcmp(arg + 6, "bare"))
			d->ts.mabi = arg + 6;
	}else if(!strncmp(arg, "--target=", 9)) {
		/* Product name (z80-bare, z80-cpm, …) first; else LLVM/GCC triple. */
		char *targ = arg + 9;
		char saved[256];

		if(strlen(targ) >= sizeof saved) {
			unknown_target(targ);
			exit(2);
		}
		strcpy(saved, targ);
		d->product = findproduct(targ);
		if(d->product) {
			if(!target_available(targ)) {
				unknown_target(saved);
				exit(2);
			}
			d->ts.march = d->product->target->arch->name;
			d->ts.os = d->product->target->platform->name;
			d->ts.mabi = NULL;
		}else if(!parsetriple(targ, &d->ts)) {
			unknown_target(saved);
			exit(2);
		}else{
			normalize_march(&d->ts);
			d->product = infer_product(&d->ts);
			if(d->product && !target_available(d->product->name)) {
				unknown_target(d->product->name);
				exit(2);
			}
		}
	}else
		return 0;
	return 1;
}

/* Options of the link, libraries among the inputs: 1 when argv[*ip] is one. */
static int
linkoption(Driver *d, int argc, char **argv, int *ip)
{
	char *arg = argv[*ip];

	if(!strcmp(arg, "-static")) {
		d->staticlink = 1;
	}else if(!strcmp(arg, "-s")) {
		/* -s: strip static symbols at link time - alef-ld's own
		 * flag (link.c's own note on why), not alef-cc's: unlike
		 * -g/-g0 (a per-compile decision affecting what a .o
		 * itself carries), whether the FINAL binary keeps
		 * .symtab/.strtab is a link-time-only decision, so this
		 * is forwarded to ldargs below instead of ccargs. */
		d->stripsyms = 1;
	}else if(!strcmp(arg, "-e")) {
		if(++*ip == argc) usage();
		d->entrysym = argv[*ip];
	}else if(!strcmp(arg, "-fstaticlibc")) {
		d->staticlibc = 1;
	}else if(!strcmp(arg, "-pie")) {
		d->linkpie = 1;
	}else if(!strcmp(arg, "-static-pie")) {
		d->linkpie = 2;
	}else if(!strcmp(arg, "-no-pie")) {
		d->linkpie = -1;
	}else if(!strcmp(arg, "-nostartfiles")) {
		d->nostartfiles = 1;
	}else if(!strcmp(arg, "-nostdlib")) {
		d->nostdlib = 1;
	}else if(!strncmp(arg, "-mstack=", 8)) {
		d->stack = arg + 8;
	}else if(!strncmp(arg, "--org=", 6)) {
		d->org = arg + 6;
	}else if(!strncmp(arg, "--limit=", 8)) {
		d->limit = arg + 8;
	}else if(!strncmp(arg, "--script=", 9)) {
		d->script = arg + 9;
	}else if(!strcmp(arg, "-T")) {
		if(++*ip == argc) usage();
		d->script = argv[*ip];
	}else if(!strncmp(arg, "--format=", 9)) {
		d->format = arg + 9;
	}else if(!strcmp(arg, "-shared")) {
		d->ld.shared = 1;
	}else if(!strcmp(arg, "-rdynamic")) {
		d->ld.exportdynamic = 1;
	}else if(startswith(arg, "-Wl,")) {
		wlopts(&d->ld, arg + 4);
	}else if(!strcmp(arg, "-Xlinker")) {
		if(++*ip == argc) usage();
		ldopt(&d->ld, argv[*ip]);
	}else if(startswith(arg, "-L")) {
		if(arg[2])
			d->libdirs[d->nlibdirs++] = arg + 2;
		else{
			if(++*ip == argc) usage();
			d->libdirs[d->nlibdirs++] = argv[*ip];
		}
	}else if(startswith(arg, "-l")) {
		/* resolved at link time, once every -L is known */
		if(arg[2])
			d->inputs[d->ninputs++] = arg;
		else{
			if(++*ip == argc) usage();
			snprintf(d->joined[d->njoined], MaxPath, "-l%s", argv[*ip]);
			d->inputs[d->ninputs++] = d->joined[d->njoined++];
		}
	}else
		return 0;
	return 1;
}

/* -M...: the dependency file. */
static int
depoption(Driver *d, int argc, char **argv, int *ip)
{
	char *arg = argv[*ip];

	if(!strcmp(arg, "-M") || !strcmp(arg, "-MM")) {
		fprintf(stderr, "alefc: %s is not supported; use -MD/-MMD\n", arg);
		exit(2);
	}else if(!strcmp(arg, "-MD") || !strcmp(arg, "-MMD")) {
		d->depmode = arg[2] == 'M' ? 2 : 1;
	}else if(!strcmp(arg, "-MP")) {
		d->depP = 1;
	}else if(!strcmp(arg, "-MG")) {
		/* missing headers as generated files: cpp default is fine */
	}else if(!strcmp(arg, "-MF")) {
		if(++*ip == argc) usage();
		d->depfile = argv[*ip];
	}else if(!strcmp(arg, "-MT") || !strcmp(arg, "-MQ")) {
		if(++*ip == argc) usage();
		d->deptarget = argv[*ip];
	}else
		return 0;
	return 1;
}

/* Every other option, and the inputs. */
static void
option(Driver *d, int argc, char **argv, int *ip)
{
	char *arg = argv[*ip];

	if(!strcmp(arg, "-6")) {
		d->native = 1; d->ccargs[d->nccargs++] = arg;
	}else if(!strcmp(arg, "-c")) {
		d->compileonly = 1;
	}else if(!strcmp(arg, "-S")) {
		d->asmonly = 1;
	}else if(!strcmp(arg, "-o")) {
		if(++*ip == argc) usage();
		d->output = argv[*ip];
	}else if(!strcmp(arg, "-I") || !strcmp(arg, "-D") ||
	          !strcmp(arg, "-U") || !strcmp(arg, "-d")) {
		if(*ip + 1 == argc) usage();
		snprintf(d->joined[d->njoined], MaxPath, "%s%s", arg, argv[*ip + 1]);
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
		++*ip;
	}else if(!strcmp(arg, "-E")) {
		d->preprocessonly = 1;
		d->ccargs[d->nccargs++] = arg;
	}else if(!strcmp(arg, "-fsyntax-only")) {
		d->syntaxonly = 1;
	}else if(!strcmp(arg, "-include") || !strcmp(arg, "-idirafter")) {
		if(*ip + 1 == argc) usage();
		d->ccargs[d->nccargs++] = arg;
		d->ccargs[d->nccargs++] = argv[*ip + 1];
		++*ip;
	}else if(!strcmp(arg, "-isystem") || !strcmp(arg, "-iquote")) {
		if(*ip + 1 == argc) usage();
		snprintf(d->joined[d->njoined], MaxPath, "-I%s", argv[*ip + 1]);
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
		++*ip;
	}else if(!strcmp(arg, "-nostdinc")) {
		setenv("ALEF_NOSTDINC", "1", 1);
	}else if(startswith(arg, "-Wa,")) {
		/* options of the assembler, as GCC: `-Wa,-Idir`, `-Wa,-I,dir` */
		char *o = d->joined[d->njoined++], *c;

		snprintf(o, MaxPath, "%s", arg + 4);
		for(c = strtok(o, ","); c != NULL && d->nasopts < MaxArgs; c = strtok(NULL, ","))
			d->asopts[d->nasopts++] = c;
	}else if(!strcmp(arg, "-x")) {
		/* the language of the inputs that follow, as GCC: c,
		 * assembler, assembler-with-cpp; none: by extension */
		if(++*ip == argc) usage();
		while(d->nlang < d->ninputs)
			d->inlang[d->nlang++] = d->curlang;
		if(!strcmp(argv[*ip], "none"))
			d->curlang = NULL;
		else if(!strcmp(argv[*ip], "c") || !strcmp(argv[*ip], "assembler") ||
		        !strcmp(argv[*ip], "assembler-with-cpp"))
			d->curlang = argv[*ip];
		else {
			fprintf(stderr, "alefc: language %s not recognized\n", argv[*ip]);
			exit(2);
		}
	}else if(!strcmp(arg, "-")) {
		fprintf(stderr, "alefc: reading the source from stdin is not supported\n");
		exit(2);
	}else if((arg[0] == '-' && (arg[1] == 'O' || arg[1] == 'W' ||
	          arg[1] == 'f' || arg[1] == 'm')) ||
	          startswith(arg, "-pedantic") ||
	          !strcmp(arg, "-pipe") || !strcmp(arg, "-pthread") ||
	          !strcmp(arg, "-save-temps") || !strcmp(arg, "-Bstatic") ||
	          !strcmp(arg, "-Bdynamic") || !strcmp(arg, "-static-libgcc") ||
	          !strcmp(arg, "-nodefaultlibs")) {
		/* host-compiler tuning / annotation: nothing to do here */
	}else if(arg[0] == '-' && missingdash(arg)) {
		fprintf(stderr, "alefc: error: unrecognized command-line option '%s'; "
			"did you mean '-%s'?\n", arg, arg);
		exit(2);
	}else if(arg[0] == '-') {
		d->ccargs[d->nccargs++] = arg;
	}else {
		d->inputs[d->ninputs++] = arg;
	}
}

/* The whole command line. */
static void
readoptions(Driver *d, int argc, char **argv)
{
	int i;

	for(i = 1; i < argc; i++) {
		if(!codeoption(d, argv[i]) && !targetoption(d, argv[i]) &&
		   !linkoption(d, argc, argv, &i) && !depoption(d, argc, argv, &i))
			option(d, argc, argv, &i);
		if(d->ninputs >= MaxArgs || d->nccargs >= MaxArgs - 2) usage();
		while(d->nlang < d->ninputs)
			d->inlang[d->nlang++] = d->curlang;
	}
	while(d->nlang < d->ninputs)
		d->inlang[d->nlang++] = d->curlang;
	if(d->ld.strip) d->stripsyms = 1;
	if(d->ld.staticlink) d->staticlink = 1;
	if(d->ld.pie) d->linkpie = d->ld.pie;
	if(d->linkpie == 2) d->staticlink = 1;	/* -static-pie is a static link */
	if(d->ld.entry && !d->entrysym) d->entrysym = d->ld.entry;
	if(d->ld.script && !d->script) d->script = d->ld.script;
}

/* A board selects the product target and maybe the layout; it adds no
 * backend. Explicit --target=/--script= on the command line win. */
static void
useboard(Driver *d)
{
	BoardSpec board;

	if(!loadboard(&board, d->boardname, d->alefinc, d->executable))
		exit(2);
	if(!d->product) {
		d->product = findproduct(board.target);
		if(!d->product) {
			fprintf(stderr, "alefc: board '%s' target '%s' unknown\n",
				d->boardname, board.target);
			exit(2);
		}
		d->ts.march = d->product->target->arch->name;
		d->ts.os = d->product->target->platform->name;
		d->ts.mabi = NULL;
	}
	if(!d->script && board.script[0]) {
		if(!resolvescript(d->scriptbuf, sizeof d->scriptbuf, board.script,
		                  board.path, d->alefinc)) {
			fprintf(stderr, "alefc: board '%s': script '%s' not found\n",
				d->boardname, board.script);
			exit(2);
		}
		d->script = d->scriptbuf;
	}
}

/* The request becomes a Target, and the cpu is checked. */
static void
resolvetarget(Driver *d)
{
	/* `-mcpu=r800` alone: the architecture whose .CPU list has it.
	 * (Ignoring it used to build silently for the host instead.) */
	if(!d->ts.march && d->ts.mcpu && cpuarch(d->ts.mcpu))
		d->ts.march = cpuarch(d->ts.mcpu);
	/* Bare metal: named product `*-bare`, triple OS `none`/`elf`/`bare`,
	 * `-mabi=bare`, or `-ffreestanding`. No OS or runtime is assumed by
	 * the generated code or the link (the freestanding build contract).
	 * This is the single point where the request becomes a Target
	 * (Arch + ABI + Platform); everything below consults its descriptor. */
	if(d->ts.mabi && !strcmp(d->ts.mabi, "bare"))		/* -mabi=bare */
		d->freestanding = 1;
	d->target = target_resolve(d->ts.march, d->ts.os, d->freestanding);
	if(!d->target) {
		fprintf(stderr, "alefc: no target for architecture '%s' on '%s'\n",
			d->ts.march ? d->ts.march : "x86_64", d->ts.os ? d->ts.os : "(default)");
		fprintf(stderr, "available targets:\n");
		list_targets(stderr);
		exit(2);
	}
	if(d->dumpmachine) {
		/* a triple target_resolve() reads back as the same target */
		printf("%s-unknown-%s\n", d->target->arch->name, d->target->platform->name);
		exit(0);
	}
	d->freestanding = d->target->caps.freestanding;
	d->hostarch = d->target->arch == target_resolve(NULL, NULL, 0)->arch;
	d->backend = backend_info(d->target->arch->id);
	d->ccargs[d->nccargs++] = "-t";
	d->ccargs[d->nccargs++] = (char *)d->target->name;
	/* An architecture with a .CPU list gets the cpu checked and passed
	 * on; elsewhere -mcpu= stays gcc tuning, accepted and ignored. */
	if(d->ts.mcpu && archcpus(d->target->arch->name) && archcpus(d->target->arch->name)->ncpus > 0) {
		if(!findcpu(archcpus(d->target->arch->name), d->ts.mcpu)) {
			/* each processor is its own architecture: -march=ez80,
			 * never z80 code labelled ez80 */
			if(cpuarch(d->ts.mcpu))
				fprintf(stderr, "alefc: cpu '%s' is not %s; it is its own "
					"architecture: -march=%s\n", d->ts.mcpu,
					d->target->arch->name, cpuarch(d->ts.mcpu));
			else {
				fprintf(stderr, "alefc: unknown cpu '%s' for %s; available: ",
					d->ts.mcpu, d->target->arch->name);
				printcpus(stderr, archcpus(d->target->arch->name));
			}
			exit(2);
		}
		snprintf(d->joined[d->njoined], MaxPath, "cpu=%s", d->ts.mcpu);
		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
	}else
		d->ts.mcpu = NULL;		/* nothing for alef-as/alef-ld either */
	sprintf(d->marcharg, "-march=%s", d->target->arch->name);
	if(d->ts.mcpu)
		sprintf(d->mcpuarg, "-mcpu=%s", d->ts.mcpu);
	if(d->ts.mabi)
		sprintf(d->mabiarg, "-mabi=%s", d->ts.mabi);
}

/* What the target makes of the link asked for: defaults, headers of its
 * own C library, and what it cannot do. */
static void
targetmodes(Driver *d)
{
	/*
	 * A hosted ELF target without a dynamic loader (riscv64-linux: alef-ld
	 * has no PLT/GOT for it) can only be linked statically. Make that the
	 * default instead of writing an executable that names the host's
	 * loader, and refuse what only a dynamic link can produce.
	 */
	if(d->target->caps.hosted && d->target->caps.elf && !d->target->caps.dynamic_link && !d->freestanding) {
		if(d->ld.shared || d->linkpie == 1) {
			fprintf(stderr, "alefc: %s needs dynamic linking, which %s does not support yet; use -static or -static-pie\n",
				d->ld.shared ? "-shared" : "-pie", d->target->name);
			exit(2);
		}
		d->staticlink = 1;
	}
	/*
	 * A cross product with its own C library (alef/libc): compile against
	 * that library's headers, never the host's, unless the build already
	 * chose a header tree (ALEF_SYSINC).
	 */
	if(d->target->sysroot_c && !(getenv("ALEF_SYSINC") && *getenv("ALEF_SYSINC")) &&
	   targetinclude(d->joined[d->njoined], MaxPath - 2, d->executable, d->alefinc, d->target->name)) {
		memmove(d->joined[d->njoined] + 2, d->joined[d->njoined], strlen(d->joined[d->njoined]) + 1);
		memcpy(d->joined[d->njoined], "-I", 2);
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
		setenv("ALEF_NOSTDINC", "1", 1);
	}
	/* Linking with alef's own libc (-static, hosted): its exit() must run, and
	 * stdout/stdin/stderr are its own variables, not the host libc's. */
	if(d->staticlink && !d->freestanding)
		d->staticlibc = 1;
	if(d->staticlibc && !d->freestanding) {
		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = "staticlibc";
	}
	/* No loader and no GOT (z80): position independence has no
	 * meaning there, so say so instead of ignoring the request. */
	if(!d->target->caps.position_independent && (d->picflag || d->pieflag || d->linkpie > 0 || d->ld.shared)) {
		fprintf(stderr, "alefc: position-independent code (-fPIC/-fPIE/-pie) is not supported for %s\n",
			d->target->arch->name);
		exit(2);
	}
	if(d->freestanding && d->ld.shared) {
		fprintf(stderr, "alefc: -shared needs a dynamic loader; not supported with -ffreestanding\n");
		exit(2);
	}
	if(d->freestanding && d->linkpie > 0) {
		fprintf(stderr, "alefc: %s needs a dynamic loader; not supported with -ffreestanding\n",
			d->linkpie == 2 ? "-static-pie" : "-pie");
		exit(2);
	}
}

/* The code options as alef-cc takes them. */
static void
codeflags(Driver *d)
{
	/*
	 * Hosted amd64 Linux is position-independent by default: -fPIE
	 * code (-fPIC when the link builds a shared
	 * object) unless a -f[no-]pic/-f[no-]pie says otherwise, and a PIE
	 * link unless -no-pie, -static or -shared (see the link step).
	 */
	d->defaultpie = d->target->caps.default_pie;
	if(d->defaultpie && !d->picexplicit) {
		if(d->ld.shared)
			d->picflag = 2;
		else
			d->pieflag = 2;
	}
	if(d->pieflag || d->picflag) {
		static char *models[] = { "pic", "PIC", "pie", "PIE" };

		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = models[(d->pieflag ? 2 : 0) + (d->pieflag ? d->pieflag : d->picflag) - 1];
	}
	if(d->sanitize) {
		snprintf(d->joined[d->njoined], MaxPath, "sanitize=%u", d->sanitize);
		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
		snprintf(d->joined[d->njoined], MaxPath, "sanitize-recover=%u", d->sanitizerecover & d->sanitize);
		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = d->joined[d->njoined++];
	}
	if(d->nostartfiles) {
		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = "nostartfiles";
	}
	if(d->speed) {
		d->ccargs[d->nccargs++] = "-f";
		d->ccargs[d->nccargs++] = "speed";
	}
	if(d->freestanding) {
		d->nostdlib = 1;
		d->staticlink = 1;
		if(d->stack) {
			snprintf(d->joined[d->njoined], MaxPath, "stack=%s", d->stack);
			d->ccargs[d->nccargs++] = "-f";
			d->ccargs[d->nccargs++] = d->joined[d->njoined++];
		}
	}
}

/* alef-cc once, over every input, with the user's own output name. */
static int
compileall(Driver *d)
{
	int i;

	if(d->output) { d->ccargs[d->nccargs++] = "-o"; d->ccargs[d->nccargs++] = d->output; }
	for(i = 0; i < d->ninputs; i++) d->ccargs[d->nccargs++] = d->inputs[i];
	return run(d->cc, d->ccargs, d->nccargs);
}

static int
ccarg(const Driver *d, const char *arg)
{
	int j;

	for(j = 0; j < d->nccargs; j++)
		if(!strcmp(d->ccargs[j], arg))
			return 1;
	return 0;
}

/* -S: the native backend's own assembly text (what alef-as would
 * assemble), one `.s` per source; nothing is assembled or linked. */
static int
printassembly(Driver *d)
{
	int nsrc = 0, has6, i, j;

	for(i = 0; i < d->ninputs; i++) {
		if(d->inputs[i][0] == '-' && d->inputs[i][1] == 'l')
			continue;
		if(suffix(d->inputs[i], ".o") || suffix(d->inputs[i], ".a") ||
		   suffix(d->inputs[i], ".so") || suffix(d->inputs[i], ".s")) {
			fprintf(stderr, "alefc: -S takes source inputs only: %s\n", d->inputs[i]);
			return 1;
		}
		nsrc++;
	}
	if(nsrc == 0) {
		fprintf(stderr, "alefc: no source to compile\n");
		return 1;
	}
	if(d->output && nsrc != 1) {
		fprintf(stderr, "alefc: cannot specify -o with -S and multiple sources\n");
		return 1;
	}
	has6 = ccarg(d, "-6");
	for(i = 0; i < d->ninputs && !d->failed; i++) {
		char *oneargs[MaxArgs], dest[MaxPath];
		int none = 0;

		if(d->inputs[i][0] == '-' && d->inputs[i][1] == 'l')
			continue;
		for(j = 0; j < d->nccargs; j++) oneargs[none++] = d->ccargs[j];
		if(!has6)
			oneargs[none++] = "-6";
		if(d->output)
			snprintf(dest, sizeof dest, "%s", d->output);
		else
			outname(dest, sizeof dest, d->inputs[i], ".s");
		oneargs[none++] = "-S";
		oneargs[none++] = "-o";
		oneargs[none++] = dest;
		oneargs[none++] = d->inputs[i];
		d->failed = run(d->cc, oneargs, none);
	}
	return d->failed;
}

/* -l<name>, found in the -L directories. */
static void
addlibrary(Driver *d, const char *name)
{
	char found[MaxPath];
	int shared = 0;

	if(d->compileonly || noop_lib(name + 2))
		return;
	if(!findlib(found, sizeof found, name + 2, d->libdirs, d->nlibdirs,
	            d->staticlink, &shared)) {
		fprintf(stderr, "alefc: cannot find %s\n", name);
		d->failed = 1;
		return;
	}
	strcpy(d->joined[d->njoined], found);
	if(shared)
		d->extralibs[d->nextralibs++] = d->joined[d->njoined++];
	else
		d->linkargs[d->nlinkargs++] = d->joined[d->njoined++];
}

/* The options that tell alef-as and alef-ld the target. */
static int
targetargs(Driver *d, char **args, int n)
{
	args[n++] = d->marcharg;
	if(d->ts.mcpu)
		args[n++] = d->mcpuarg;
	if(d->ts.mabi)
		args[n++] = d->mabiarg;
	return n;
}

static int
assemble(Driver *d, char *src, char *obj)
{
	char *args[MaxArgs];
	int n, j;

	n = targetargs(d, args, 0);
	for(j = 0; j < d->nasopts; j++)
		args[n++] = d->asopts[j];
	args[n++] = "-o";
	args[n++] = obj;
	args[n++] = src;
	return run(d->assembler, args, n);
}

/* `.S` (or -x assembler-with-cpp): assembly through the C preprocessor
 * first, as GCC does - -I/-D/-U apply and __ASSEMBLER__ is defined. */
static int
assemblecpp(Driver *d, char *src, char *obj)
{
	char *args[MaxArgs], *text;
	int n = 0, j, failed;

	text = d->joined[d->njoined++];
	snprintf(text, MaxPath, "%s.s", obj);
	for(j = 0; j < d->nccargs; j++) args[n++] = d->ccargs[j];
	args[n++] = "-D__ASSEMBLER__=1";
	args[n++] = "-x";
	args[n++] = "assembler-with-cpp";
	args[n++] = "-E";
	args[n++] = "-o";
	args[n++] = text;
	args[n++] = src;
	failed = run(d->cc, args, n);
	if(!failed)
		failed = assemble(d, text, obj);
	remove(text);
	return failed;
}

/* -MD/-MMD: the dependency file of the object made from src. */
static int
depargs(Driver *d, const char *src, char **args, int n)
{
	char objf[MaxPath];

	if(d->compileonly && d->output && strlen(d->output) < sizeof objf)
		strcpy(objf, d->output);
	else
		objname(objf, sizeof objf, src);
	args[n++] = d->depmode == 2 ? "-MMD" : "-MD";
	if(d->depP)
		args[n++] = "-MP";
	args[n++] = "-MF";
	if(d->depfile)
		args[n++] = d->depfile;
	else{
		depname(d->joined[d->njoined], MaxPath, objf);
		args[n++] = d->joined[d->njoined++];
	}
	args[n++] = "-MT";
	if(d->deptarget)
		args[n++] = d->deptarget;
	else{
		strcpy(d->joined[d->njoined], objf);
		args[n++] = d->joined[d->njoined++];
	}
	return n;
}

/*
 * Internal compiler boundary: ccargs already carries `-t target` (the
 * resolved Target), so parsing, data model and native codegen see the same
 * target the assembler/linker will receive.  A `.o` output selects the
 * native backend by itself.  A backend that does not write objects itself
 * (BackendInfo) prints table-assembler text - which needs -6, or alef-cc
 * would emit C99 text - and the same alef-as used for hand-written sources
 * assembles it.
 */
static int
compile(Driver *d, char *src, char *obj)
{
	char *args[MaxArgs], *text;
	int n = 0, j, failed;

	for(j = 0; j < d->nccargs; j++) args[n++] = d->ccargs[j];
	if(d->depmode)
		n = depargs(d, src, args, n);
	if(d->backend->direct_object) {
		args[n++] = "-o";
		args[n++] = obj;
		args[n++] = src;
		return run(d->cc, args, n);
	}
	if(!ccarg(d, "-6"))
		args[n++] = "-6";
	text = d->joined[d->njoined++];
	snprintf(text, MaxPath, "%s.s", obj);
	args[n++] = "-S";
	args[n++] = "-o";
	args[n++] = text;
	args[n++] = src;
	failed = run(d->cc, args, n);
	if(!failed)
		failed = assemble(d, text, obj);
	remove(text);
	return failed;
}

/* Every input becomes an argument of the link: sources their objects. */
static void
makeobjects(Driver *d)
{
	char *in, *obj;
	int i, kind;

	for(i = 0; i < d->ninputs && !d->failed; i++) {
		in = d->inputs[i];
		if(in[0] == '-' && in[1] == 'l') {
			addlibrary(d, in);
			continue;
		}
		if(suffix(in, ".o") || suffix(in, ".a")) {
			d->linkargs[d->nlinkargs++] = in;
			continue;
		}
		/*
		 * A real ELF shared library given by path - same shape a host
		 * `cc` link line accepts (`... main.o /path/to/lpeg.so -o vix`).
		 * Not compiled; forwarded to alef-ld as an extra `-extralib`.
		 */
		if(suffix(in, ".so")) {
			if(d->nextralibs >= MaxArgs) usage();
			d->extralibs[d->nextralibs++] = in;
			continue;
		}
		obj = d->temporary[d->ntemporary];
		snprintf(obj, MaxPath, "%s.alefc-%lu-%d.o", d->output ? d->output : "a.out",
			(unsigned long)clock(), d->ntemporary);
		kind = asmkind(in, d->inlang[i]);
		d->failed = kind == 2 ? assemblecpp(d, in, obj) :
			kind ? assemble(d, in, obj) : compile(d, in, obj);
		d->tempsrc[d->ntemporary++] = in;
		d->linkargs[d->nlinkargs++] = obj;
	}
}

/* -c: the objects are what was asked for. */
static void
keepobjects(Driver *d)
{
	if(d->nlinkargs != d->ntemporary) {
		fprintf(stderr, "alefc: object output takes source inputs only\n");
		d->failed = 1;
	}else if(d->output && d->ntemporary != 1) {
		fprintf(stderr, "alefc: cannot specify -o with -c and multiple sources\n");
		d->failed = 1;
	}else if(d->ntemporary == 0) {
		fprintf(stderr, "alefc: no source to compile\n");
		d->failed = 1;
	}else{
		int k;
		char dest[MaxPath];

		for(k = 0; k < d->ntemporary && !d->failed; k++) {
			if(d->output)
				snprintf(dest, sizeof dest, "%s", d->output);
			else
				objname(dest, sizeof dest, d->tempsrc[k]);
			if(rename(d->temporary[k], dest) != 0) {
				fprintf(stderr, "alefc: cannot write object output %s\n", dest);
				d->failed = 1;
			}else
				d->temporary[k][0] = 0;	/* moved: nothing to remove */
		}
	}
}

/* Hosted `-static`: Alef crt + libc (+ libposix) unless the user already
 * passed them, or -nostdlib. Entry defaults to crt1's `_start` (same
 * contract as test-libc-c). */
static void
findstaticlibc(Driver *d)
{
	char libcd[MaxPath];

	if(d->staticlink && !d->nostdlib && !d->freestanding &&
	   !linkarg_has(d->linkargs, d->nlinkargs, "libc.a") &&
	   findlibcd(libcd, sizeof libcd, d->executable, d->alefinc, &d->ts)) {
		if(strlen(libcd) + 8 < sizeof d->crt1path) {
			strcpy(d->crt1path, libcd);
			strcat(d->crt1path, "/crt1.o");
			d->have_crt = readable(d->crt1path);
		}
		if(strlen(libcd) + 8 < sizeof d->libcpath) {
			strcpy(d->libcpath, libcd);
			strcat(d->libcpath, "/libc.a");
			d->have_libc = readable(d->libcpath);
		}
		if(strlen(libcd) + 12 < sizeof d->posixpath) {
			strcpy(d->posixpath, libcd);
			strcat(d->posixpath, "/libposix.a");
			d->have_posix = readable(d->posixpath);
		}
		if(d->have_crt && !d->entrysym)
			d->entrysym = "_start";
	}
}

/* dir on the end of the colon-separated list. */
static void
addpath(char *list, const char *dir)
{
	size_t cur = strlen(list), add = strlen(dir);

	if(cur + 1 + add + 1 > MaxPath) usage();
	if(cur > 0)
		list[cur++] = ':';
	memcpy(list + cur, dir, add + 1);
}

/*
 * RUNPATH: alefc's own runtime directory first, then the directory of
 * every extra `.so` so ld.so finds them at load time the same way a host
 * linker's DT_RUNPATH from a full-path `.so` input does.  A shared object
 * gets installed elsewhere: only the run paths its link line asked for.
 */
static void
runpath(Driver *d)
{
	char dir[MaxPath], *list, *slash;
	int e;

	list = d->joined[d->njoined];
	list[0] = 0;
	if(!d->ld.shared) {
		addpath(list, d->runtimedir);
		for(e = 0; e < d->nextralibs; e++) {
			snprintf(dir, sizeof dir, "%s", d->extralibs[e]);
			slash = strrchr(dir, '/');
			if(slash)
				*slash = 0;
			else
				strcpy(dir, ".");
			addpath(list, dir);
		}
	}
	for(e = 0; e < d->ld.nrpaths; e++)
		addpath(list, d->ld.rpaths[e]);
	if(list[0]) {
		d->ldargs[d->nld++] = "-runpath";
		d->ldargs[d->nld++] = d->joined[d->njoined++];
	}
}

/* How the output is linked: static, dynamic, PIE, a shared object. */
static void
linkmode(Driver *d)
{
	/* alef-ld's default is already a genuine static link of this
	 * project's Obj6 .o/.a inputs. The driver historically hid that
	 * mode by unconditionally requesting the host's dynamic loader and
	 * libalefrt.so. `-static` exposes the existing linker mode without
	 * forwarding a meaningless frontend flag. */
	if(!d->target->caps.dynamic_link) d->staticlink = 1;
	if(!d->staticlink) {
		int e;

		d->ldargs[d->nld++] = "-d";
		d->ldargs[d->nld++] = "-extralib";
		d->ldargs[d->nld++] = d->runtime;
		for(e = 0; e < d->nextralibs; e++) {
			d->ldargs[d->nld++] = "-extralib";
			d->ldargs[d->nld++] = d->extralibs[e];
		}
		runpath(d);
	}else if(d->nextralibs > 0) {
		/* Dynamic executable with static Alef archives + host
		 * shared libraries: `-static` selects libc.a/libposix.a
		 * (and crt1), not ET_EXEC-without-INTERP. Unresolved
		 * symbols become DT_NEEDED imports via `-d`; Alef
		 * definitions stay out of .dynsym (no interposition).
		 * A full-path .so selects the DT_NEEDED provider but must
		 * not silently bake its build directory into DT_RUNPATH. */
		int e;

		d->ldargs[d->nld++] = "-d";
		for(e = 0; e < d->nextralibs; e++) {
			d->ldargs[d->nld++] = "-extralib";
			d->ldargs[d->nld++] = d->extralibs[e];
		}
	}
	if(d->linkpie == 0 && d->defaultpie && !d->staticlink && !d->ld.shared)
		d->linkpie = 1;
	if(d->ld.shared){
		d->ldargs[d->nld++] = "-shared";
		/* the Alef runtime's directory, when the object uses it */
		d->ldargs[d->nld++] = "-needed-runpath";
		d->ldargs[d->nld++] = d->runtimedir;
		if(d->ld.soname){
			d->ldargs[d->nld++] = "-soname";
			d->ldargs[d->nld++] = d->ld.soname;
		}
		if(d->ld.versionscript){
			d->ldargs[d->nld++] = "-version-script";
			d->ldargs[d->nld++] = d->ld.versionscript;
		}
	}else if(d->linkpie > 0)
		d->ldargs[d->nld++] = "-pie";
	if(d->ld.exportdynamic && !d->ld.shared && !d->staticlink)
		d->ldargs[d->nld++] = "-E";
	d->nld = targetargs(d, d->ldargs, d->nld);
}

/* The image: its format, where it goes and where it must end. */
static void
imageargs(Driver *d)
{
	/* Raw image defaults: z80 (CP/M .COM or bare ROM) and any
	 * `*-bare` target (capability raw_binary).  Freestanding ELF
	 * targets (`*-elf`) default to ELF so qemu-user tests keep
	 * working. */
	if(d->format) {
		snprintf(d->joined[d->njoined], MaxPath, "--format=%s", d->format);
		d->ldargs[d->nld++] = d->joined[d->njoined++];
	}else if(d->target->caps.raw_binary)
		d->ldargs[d->nld++] = "--format=bin";
	if(d->script) {
		/* "--script=" is 9 chars + script + NUL */
		if(strlen(d->script) + 10 > MaxPath) {
			fprintf(stderr, "alefc: --script= path too long\n");
			d->failed = 1;
		}else{
			strcpy(d->joined[d->njoined], "--script=");
			strcat(d->joined[d->njoined], d->script);
			d->ldargs[d->nld++] = d->joined[d->njoined++];
		}
	}else if(d->org) {
		snprintf(d->joined[d->njoined], MaxPath, "--org=%s", d->org);
		d->ldargs[d->nld++] = d->joined[d->njoined++];
	}else if(d->target->org) {
		/* z80: reset vector when bare; CP/M loads at 0x100 */
		snprintf(d->joined[d->njoined], MaxPath, "--org=%s", d->target->org);
		d->ldargs[d->nld++] = d->joined[d->njoined++];
	}
	/*
	 * Where a 16-bit address space ends the image: CP/M's at the
	 * top of the TPA (the BDOS; ALEF_CPM_TPA_TOP, the machine's
	 * own, or a 64K CP/M 2.2's), bare at 64K, unless a memory
	 * script lays the regions out.
	 */
	if(!d->limit && !d->script && d->target->caps.raw_binary &&
	   target_info(d->target->abi->data_model)->pointer_size == 2) {
		if(d->target->platform->id == TARGET_PLATFORM_CPM)
			d->limit = getenv("ALEF_CPM_TPA_TOP") && *getenv("ALEF_CPM_TPA_TOP") ?
				getenv("ALEF_CPM_TPA_TOP") : "0xe400";
		else
			d->limit = "0x10000";
	}
	if(d->limit) {
		snprintf(d->joined[d->njoined], MaxPath, "--limit=%s", d->limit);
		d->ldargs[d->nld++] = d->joined[d->njoined++];
	}
}

/* Symbols, map and debugging of the link. */
static void
symbolargs(Driver *d)
{
	int i;

	for(i = 0; i < d->ld.ndefsyms; i++) {
		snprintf(d->joined[d->njoined], MaxPath, "--defsym=%s", d->ld.defsyms[i]);
		d->ldargs[d->nld++] = d->joined[d->njoined++];
	}
	if(d->ld.map) {
		d->ldargs[d->nld++] = "-m";
		d->ldargs[d->nld++] = d->ld.map;
	}
	if(d->entrysym) {
		d->ldargs[d->nld++] = "-e";
		d->ldargs[d->nld++] = d->entrysym;
	}
	if(d->stripsyms)
		d->ldargs[d->nld++] = "-s";
	/* -g on a raw image: beside it the ELF a debugger reads, the
	 * output's name with .elf for its extension (x.elf: x.debug.elf) */
	if(d->debuglink && (d->format ? !strcmp(d->format, "bin") : d->target->caps.raw_binary)) {
		const char *o = d->output ? d->output : "a.out";
		const char *dot = strrchr(o, '.'), *slash = strrchr(o, '/');
		int stem = dot != NULL && (slash == NULL || dot > slash) && dot > o ? (int)(dot - o) : (int)strlen(o);

		snprintf(d->joined[d->njoined], MaxPath, "--debug=%.*s%s", stem, o,
			dot != NULL && !strcmp(o + stem, ".elf") ? ".debug.elf" : ".elf");
		d->ldargs[d->nld++] = d->joined[d->njoined++];
	}
}

/* The target's own libraries (its sysroot), after everything else. */
static void
sysrootlibs(Driver *d)
{
	const char *names[4];
	char *libpath[4];
	const char *systarget;
	int j, have, nl;

	/*
	 * Sysroot by target: bare never pulls libcpm from the
	 * cpm tree; hosted z80 uses the cpm sysroot. The
	 * concurrency runtime first: it calls into the other two.
	 */
	systarget = d->target->name;
	names[0] = d->target->sysroot_alef;
	names[1] = d->target->sysroot_libc;
	names[2] = d->target->sysroot_c;
	names[3] = d->target->sysroot_support;
	libpath[0] = d->joined[d->njoined];
	libpath[1] = d->joined[d->njoined + 1];
	libpath[2] = d->joined[d->njoined + 2];
	libpath[3] = d->joined[d->njoined + 3];
	for(nl = 0; nl < 4; nl++) {
		if(names[nl] == NULL || (nl <= 2 && d->nostdlib))
			continue;
		have = 0;
		for(j = 0; j < d->ninputs; j++)
			if(strstr(d->inputs[j], names[nl])) have = 1;
		if(have) continue;
		if(!targetlib(libpath[nl], MaxPath, d->executable, d->alefinc,
		              systarget, names[nl])) {
			fprintf(stderr, "alefc: %s runtime %s not found (target %s)\n",
				d->target->arch->name, names[nl], systarget);
			d->failed = 1;
			break;
		}
		d->ldargs[d->nld++] = libpath[nl];
	}
}

/* The runtimes and standard libraries this link needs. */
static void
linklibs(Driver *d)
{
	/* -fsanitize=: the __ubsan_handle_* runtime, built next to
	 * libalefrt.so.  Without a C library (-nostdlib, freestanding)
	 * the program defines the handlers itself. */
	if(d->sanitize && !d->nostdlib && !d->freestanding) {
		toolpath(d->ubsanlib, sizeof d->ubsanlib, d->executable, "libalefubsan6.a");
		if(getenv("ALEF_UBSANLIB")) snprintf(d->ubsanlib, sizeof d->ubsanlib, "%s", getenv("ALEF_UBSANLIB"));
		if(access(d->ubsanlib, R_OK) != 0) {
			fprintf(stderr, "alefc: -fsanitize: runtime %s not found\n", d->ubsanlib);
			d->failed = 1;
		}
		d->ldargs[d->nld++] = d->ubsanlib;
	}
	/* Alef stdlib (nrand/abs/hypot, ...): native obj6 archive built
	 * next to libalefrt.so. Optional - missing is fine for programs
	 * that do not call into it (same as the C99 sample path always
	 * linking libalefstd.a). On -static, also pull libalefrt6.a
	 * (concurrency + Plan9-port layer built against alef/libc).
	 * Both are built for the default target's architecture, so
	 * another one (z80-cpm) must not get them. */
	if(!d->nostdlib && !d->freestanding && d->hostarch && access(d->libstd, R_OK) == 0)
		d->ldargs[d->nld++] = d->libstd;
	if(d->staticlink && !d->nostdlib && !d->freestanding && d->hostarch &&
	   access(d->runtimestatic, R_OK) == 0)
		d->ldargs[d->nld++] = d->runtimestatic;
	if(d->have_crt)
		d->ldargs[d->nld++] = d->crt1path;
	if(d->have_libc)
		d->ldargs[d->nld++] = d->libcpath;
	if(d->have_posix)
		d->ldargs[d->nld++] = d->posixpath;
	if(d->target->sysroot_support || d->target->sysroot_alef || d->target->sysroot_c)
		sysrootlibs(d);
}

static void
linkoutput(Driver *d)
{
	int i;

	if(d->ld.shared && d->staticlink) {
		fprintf(stderr, "alefc: -shared with -static: a shared object is always dynamic\n");
		d->failed = 1;
	}
	if(d->linkpie == 1 && d->staticlink && !d->ld.shared) {
		fprintf(stderr, "alefc: -pie with -static: a static PIE is -static-pie\n");
		d->failed = 1;
	}
	findstaticlibc(d);
	linkmode(d);
	imageargs(d);
	symbolargs(d);
	d->ldargs[d->nld++] = "-o";
	d->ldargs[d->nld++] = d->output ? d->output : "a.out";
	for(i = 0; i < d->nlinkargs; i++) d->ldargs[d->nld++] = d->linkargs[i];
	linklibs(d);
	if(!d->failed)
		d->failed = run(d->linker, d->ldargs, d->nld);
}

int
main(int argc, char **argv)
{
	static Driver driver;	/* too large for a small stack (valgrind's) */
	Driver *d = &driver;
	int i, rc;

	d->ts.march = getenv("ALEF_ARCH");
	d->sanitizerecover = SanitizeUndefined;
	argv = expandflags(&argc, argv);
	selfpath(d->executable, sizeof d->executable, argv[0]);
	if(strlen(ALEF_INCLUDEDIR) + 1 > sizeof d->alefinc) usage();
	strcpy(d->alefinc, ALEF_INCLUDEDIR);
	if(getenv("ALEFINC") && *getenv("ALEFINC")){
		if(strlen(getenv("ALEFINC")) + 1 > sizeof d->alefinc) usage();
		strcpy(d->alefinc, getenv("ALEFINC"));
	}
	load_manifest(d->executable, d->alefinc);
	if(answer(d, argc, argv, &rc))
		return rc;

	d->joined = malloc(MaxArgs * sizeof *d->joined);
	d->temporary = malloc(MaxArgs * sizeof *d->temporary);
	for(i = 0; i < MaxArgs; i++) {
		d->joined[i] = malloc(MaxPath);
		d->temporary[i] = malloc(MaxPath);
	}
	findtools(d, argv[0]);
	readoptions(d, argc, argv);
	if(d->ninputs == 0 && !d->dumpmachine) {
		fprintf(stderr, "alefc: fatal error: no input files\n"
			"compilation terminated.\n");
		exit(1);
	}
	if(d->boardname)
		useboard(d);
	resolvetarget(d);
	targetmodes(d);
	codeflags(d);

	if(d->preprocessonly)
		return compileall(d);
	if(d->syntaxonly) {
		d->ccargs[d->nccargs++] = "-d";
		d->ccargs[d->nccargs++] = "q";	/* parse and check, emit nothing */
	}
	/* Behave like a compiler driver for user-facing invocations: an output
	 * without the C suffix is a native object or executable.  The C99 backend
	 * remains available by naming its intermediate output explicitly; the
	 * build uses this form for samples and the Alef standard library. */
	if(!d->native && (!d->output || !suffix(d->output, ".c"))) {
		d->native = 1;
	}

	if(!d->native)
		return compileall(d);
	if(d->asmonly && !d->syntaxonly)
		return printassembly(d);

	makeobjects(d);
	if(d->syntaxonly) {
		/* checking was all that was asked: nothing to keep or link */
	}else if(!d->failed && (d->compileonly || (d->output && suffix(d->output, ".o"))))
		keepobjects(d);
	else if(!d->failed)
		linkoutput(d);
	for(i = 0; i < d->ntemporary; i++) remove(d->temporary[i]);
	return d->failed;
}
