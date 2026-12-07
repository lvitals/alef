/*
 * compare_codegen: compare the machine code of two x86-64 ELF executables,
 * typically one built by alefc and one by a reference compiler (gcc, clang).
 *
 * Usage: compare_codegen [-o output-dir] alef-binary reference-binary [function ...]
 *
 * Neither input is modified. The tool reads them through binutils
 * (objdump, readelf, size, nm, strip) and writes to output-dir:
 *
 *   summary.tsv    per binary: file and stripped size, .text/.data/.bss,
 *                  instruction count, REX prefixes
 *   opcodes.tsv    per binary: how often each mnemonic occurs
 *   functions.tsv  instruction count of each named function in both
 *   <label>.report the raw binutils views (headers, sections, symbols…)
 *
 * The REX columns matter for amd64 code quality: a REX prefix (0x40-0x4f)
 * costs a byte. 0x40 ("neutral") is needed only to reach the byte
 * registers spl, bpl, sil, dil and r8b-r15b; any other neutral REX is a
 * redundant byte the encoder could have left out.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { Maxline = 4096, Maxops = 4096, Maxpath = 4096 };

typedef struct Opcount Opcount;
struct Opcount {
	char name[32];
	long n;
};

typedef struct Stats Stats;
struct Stats {
	long instructions;
	long rex, rexneutral, rexextended;
	long neutralneeded, neutralredundant;
	Opcount ops[Maxops];
	int nops;
};

static char outdir[Maxpath];

static void
die(const char *msg, const char *arg)
{
	fprintf(stderr, "compare_codegen: %s%s%s\n", msg, arg ? ": " : "", arg ? arg : "");
	exit(1);
}

static void
usage(void)
{
	fprintf(stderr, "usage: compare_codegen [-o output-dir] alef-binary reference-binary [function ...]\n");
	exit(2);
}

/* Quote s for /bin/sh between single quotes. */
static void
shquote(char *out, size_t cap, const char *s)
{
	size_t n = 0;

	if(cap < 3)
		die("path too long", s);
	out[n++] = '\'';
	for(; *s; s++) {
		if(n + 6 >= cap)
			die("path too long", s);
		if(*s == '\'') {
			memcpy(out + n, "'\\''", 4);
			n += 4;
		} else
			out[n++] = *s;
	}
	out[n++] = '\'';
	out[n] = 0;
}

static FILE *
pipefrom(const char *fmt, const char *a, const char *b)
{
	char cmd[3 * Maxpath];
	FILE *f;

	snprintf(cmd, sizeof cmd, fmt, a, b);
	f = popen(cmd, "r");
	if(f == NULL)
		die("cannot run", cmd);
	return f;
}

static int
ishexbyte(const char *s)
{
	static const char hex[] = "0123456789abcdefABCDEF";

	return strlen(s) == 2 && strchr(hex, s[0]) && strchr(hex, s[1]);
}

/* Legacy and segment prefixes that may come before a REX byte. */
static int
islegacyprefix(unsigned b)
{
	switch(b) {
	case 0xf0: case 0xf2: case 0xf3: case 0x2e: case 0x36:
	case 0x3e: case 0x26: case 0x64: case 0x65: case 0x66: case 0x67:
		return 1;
	}
	return 0;
}

/* Does the instruction text name a byte register only REX can reach? */
static int
usesrexbyte(const char *text)
{
	static const char *regs[] = {
		"%spl", "%bpl", "%sil", "%dil", "%r8b", "%r9b", "%r10b", "%r11b",
		"%r12b", "%r13b", "%r14b", "%r15b", NULL
	};
	const char *p, *e;
	int i;

	for(i = 0; regs[i]; i++)
		for(p = text; (p = strstr(p, regs[i])) != NULL; p++) {
			e = p + strlen(regs[i]);
			if(!(*e == '_' || (*e >= '0' && *e <= '9') ||
			     (*e >= 'a' && *e <= 'z') || (*e >= 'A' && *e <= 'Z')))
				return 1;
		}
	return 0;
}

static void
countop(Stats *s, const char *op)
{
	int i;

	for(i = 0; i < s->nops; i++)
		if(strcmp(s->ops[i].name, op) == 0) {
			s->ops[i].n++;
			return;
		}
	if(s->nops == Maxops)
		return;
	snprintf(s->ops[s->nops].name, sizeof s->ops[0].name, "%s", op);
	s->ops[s->nops++].n = 1;
}

/*
 * An objdump -d instruction line is
 *   "  401000:\t48 89 e5             \tmov    %rsp,%rbp"
 * address, raw bytes, then the mnemonic and operands.
 */
static void
scan(const char *bin, Stats *s)
{
	char q[2 * Maxpath], line[Maxline], *addr, *bytes, *text, *tok, *save;
	char op[32];
	int neutral, rexseen;
	unsigned b;
	FILE *f;

	shquote(q, sizeof q, bin);
	f = pipefrom("objdump -d %s 2>/dev/null", q, NULL);
	while(fgets(line, sizeof line, f)) {
		addr = line + strspn(line, " ");
		if(addr[strspn(addr, "0123456789abcdef")] != ':' || !strchr("0123456789abcdef", *addr))
			continue;
		bytes = strchr(addr, '\t');
		if(bytes == NULL)
			continue;
		bytes++;
		text = strchr(bytes, '\t');
		if(text == NULL)	/* continuation of a long instruction's bytes */
			continue;
		*text++ = 0;
		text[strcspn(text, "\n")] = 0;
		s->instructions++;

		neutral = rexseen = 0;
		for(tok = strtok_r(bytes, " ", &save); tok; tok = strtok_r(NULL, " ", &save)) {
			if(!ishexbyte(tok))
				break;
			b = (unsigned)strtoul(tok, NULL, 16);
			if(islegacyprefix(b))
				continue;
			if(b >= 0x40 && b <= 0x4f) {
				rexseen = 1;
				if(b == 0x40)
					neutral = 1;
				continue;
			}
			break;
		}
		if(rexseen) {
			s->rex++;
			if(neutral)
				s->rexneutral++;
			else
				s->rexextended++;
		}
		if(neutral) {
			if(usesrexbyte(text))
				s->neutralneeded++;
			else
				s->neutralredundant++;
		}
		if(sscanf(text, "%31s", op) == 1)
			countop(s, op);
	}
	pclose(f);
}

static long
filesize(const char *path)
{
	struct stat st;

	if(stat(path, &st) != 0)
		die("cannot stat", path);
	return (long)st.st_size;
}

static long
sectionsize(const char *bin, const char *section)
{
	char q[2 * Maxpath], line[Maxline], name[256];
	long size, found = 0;
	FILE *f;

	shquote(q, sizeof q, bin);
	f = pipefrom("size -A %s 2>/dev/null", q, NULL);
	while(fgets(line, sizeof line, f))
		if(sscanf(line, "%255s %ld", name, &size) == 2 && strcmp(name, section) == 0)
			found = size;
	pclose(f);
	return found;
}

static long
strippedsize(const char *bin, const char *label)
{
	char tmp[Maxpath + 64], qb[2 * Maxpath], qt[2 * Maxpath + 128], cmd[5 * Maxpath + 256];
	long n;

	snprintf(tmp, sizeof tmp, "%s/.%s.stripped", outdir, label);
	shquote(qb, sizeof qb, bin);
	shquote(qt, sizeof qt, tmp);
	snprintf(cmd, sizeof cmd, "cp %s %s && strip --strip-all %s", qb, qt, qt);
	if(system(cmd) != 0)
		die("strip failed for", bin);
	n = filesize(tmp);
	unlink(tmp);
	return n;
}

static long
functioninstructions(const char *bin, const char *fn)
{
	char qb[2 * Maxpath], qf[2 * Maxpath], line[Maxline], *p;
	long n = 0;
	FILE *f;

	shquote(qb, sizeof qb, bin);
	shquote(qf, sizeof qf, fn);
	f = pipefrom("objdump -d --disassemble=%s %s 2>/dev/null", qf, qb);
	while(fgets(line, sizeof line, f)) {
		p = line + strspn(line, " ");
		if(strchr("0123456789abcdef", *p) && p[strspn(p, "0123456789abcdef")] == ':' &&
		   strchr(p, '\t') && strchr(strchr(p, '\t') + 1, '\t'))
			n++;
	}
	pclose(f);
	return n;
}

/* The raw binutils views of one binary, for reading by eye. */
static void
report(const char *label, const char *bin)
{
	static const struct { const char *title, *cmd; } views[] = {
		{ "FILE", "file %s" },
		{ "SIZE", "size %s" },
		{ "SIZE -A", "size -A %s" },
		{ "ELF HEADER", "readelf -hW %s" },
		{ "PROGRAM HEADERS", "readelf -lW %s" },
		{ "SECTIONS", "readelf -SW %s" },
		{ "DYNAMIC", "readelf -dW %s" },
		{ "DYNAMIC SYMBOLS", "readelf --dyn-syms -W %s" },
		{ "RELOCATIONS", "readelf -rW %s" },
		{ "50 LARGEST SYMBOLS", "nm -S --size-sort --radix=d %s | tail -50" },
	};
	char path[Maxpath + 64], qb[2 * Maxpath], qr[2 * Maxpath + 128], cmd[6 * Maxpath + 512], view[3 * Maxpath];
	size_t i;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s.report", outdir, label);
	f = fopen(path, "w");
	if(f == NULL)
		die("cannot create", path);
	fclose(f);
	shquote(qb, sizeof qb, bin);
	shquote(qr, sizeof qr, path);
	for(i = 0; i < sizeof views / sizeof views[0]; i++) {
		snprintf(view, sizeof view, views[i].cmd, qb);
		snprintf(cmd, sizeof cmd, "{ echo '========== %s =========='; %s; echo; } >> %s 2>&1",
			views[i].title, view, qr);
		if(system(cmd) == -1)
			die("cannot run", cmd);
	}
}

static int
bycount(const void *a, const void *b)
{
	const Opcount *x = a, *y = b;

	if(x->n != y->n)
		return x->n < y->n ? 1 : -1;
	return strcmp(x->name, y->name);
}

static FILE *
create(const char *name)
{
	char path[Maxpath + 64];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", outdir, name);
	f = fopen(path, "w");
	if(f == NULL)
		die("cannot create", path);
	return f;
}

int
main(int argc, char **argv)
{
	static Stats stats[2];
	const char *label[2] = { "alef", "reference" }, *bin[2], *deffn[] = { "main" };
	const char **fns;
	FILE *summary, *opcodes, *functions;
	int i, j, nfns;

	argv++, argc--;
	if(argc >= 2 && strcmp(argv[0], "-o") == 0) {
		snprintf(outdir, sizeof outdir, "%s", argv[1]);
		if(mkdir(outdir, 0777) != 0 && errno != EEXIST)
			die("cannot create", outdir);
		argv += 2, argc -= 2;
	}
	if(argc < 2)
		usage();
	bin[0] = argv[0];
	bin[1] = argv[1];
	for(i = 0; i < 2; i++) {
		struct stat st;

		if(stat(bin[i], &st) != 0 || !S_ISREG(st.st_mode))
			die("not a file", bin[i]);
	}
	fns = argc > 2 ? (const char **)argv + 2 : deffn;
	nfns = argc > 2 ? argc - 2 : 1;
	if(outdir[0] == 0) {
		snprintf(outdir, sizeof outdir, "/tmp/alef-codegen.XXXXXX");
		if(mkdtemp(outdir) == NULL)
			die("cannot create a temporary directory", NULL);
	}

	summary = create("summary.tsv");
	opcodes = create("opcodes.tsv");
	fprintf(summary, "label\tfile_bytes\tstripped_bytes\ttext_bytes\tdata_bytes\tbss_bytes"
		"\tinstructions\trex_prefixes\trex_neutral_40\trex_extended"
		"\tneutral_rex_byte_required\tneutral_rex_redundant_candidate\n");
	fprintf(opcodes, "label\topcode\tcount\n");
	for(i = 0; i < 2; i++) {
		Stats *s = &stats[i];

		scan(bin[i], s);
		fprintf(summary, "%s\t%ld\t%ld\t%ld\t%ld\t%ld\t%ld\t%ld\t%ld\t%ld\t%ld\t%ld\n",
			label[i], filesize(bin[i]), strippedsize(bin[i], label[i]),
			sectionsize(bin[i], ".text"), sectionsize(bin[i], ".data"),
			sectionsize(bin[i], ".bss"), s->instructions, s->rex, s->rexneutral,
			s->rexextended, s->neutralneeded, s->neutralredundant);
		qsort(s->ops, s->nops, sizeof s->ops[0], bycount);
		for(j = 0; j < s->nops; j++)
			fprintf(opcodes, "%s\t%s\t%ld\n", label[i], s->ops[j].name, s->ops[j].n);
		report(label[i], bin[i]);
	}
	fclose(summary);
	fclose(opcodes);

	functions = create("functions.tsv");
	fprintf(functions, "function\talef\treference\n");
	for(j = 0; j < nfns; j++)
		fprintf(functions, "%s\t%ld\t%ld\n", fns[j],
			functioninstructions(bin[0], fns[j]), functioninstructions(bin[1], fns[j]));
	fclose(functions);

	printf("Codegen comparison: %s\n\n", outdir);
	printf("%-10s %10s %10s %10s %12s %8s %8s\n", "label", "file", "stripped", ".text",
		"instructions", "rex", "rex-40");
	for(i = 0; i < 2; i++)
		printf("%-10s %10ld %10ld %10ld %12ld %8ld %8ld\n", label[i], filesize(bin[i]),
			strippedsize(bin[i], label[i]), sectionsize(bin[i], ".text"),
			stats[i].instructions, stats[i].rex, stats[i].rexneutral);
	printf("\n%-24s %10s %10s\n", "function", "alef", "reference");
	for(j = 0; j < nfns; j++)
		printf("%-24s %10ld %10ld\n", fns[j], functioninstructions(bin[0], fns[j]),
			functioninstructions(bin[1], fns[j]));
	return 0;
}
