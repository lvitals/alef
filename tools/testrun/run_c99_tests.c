/* C99 compile/run tests. Replaces tests/run-c99-tests.sh
 *
 * Usage: run_c99_tests <path-to-alefc>
 */
#include "util.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t
elfle16(const unsigned char *p)
{
	return (uint16_t)p[0] | (uint16_t)p[1] << 8;
}

static uint32_t
elfle32(const unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
		(uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t
elfle64(const unsigned char *p)
{
	return (uint64_t)elfle32(p) | (uint64_t)elfle32(p + 4) << 32;
}

static int
elfstrhas(const unsigned char *buf, uint64_t off, uint64_t sz, const char *want)
{
	uint64_t i;

	for(i = 0; i < sz; ){
		const char *s = (const char *)(buf + off + i);
		size_t n = strnlen(s, (size_t)(sz - i));

		if(n == sz - i)
			return 0;
		if(strcmp(s, want) == 0)
			return 1;
		i += n + 1;
	}
	return 0;
}

/* The weak-alias fixture must preserve both public names at exactly the
 * same range in the linked ELF symbol table. */
static int
check_alias_symbols(const char *path)
{
	FILE *f;
	unsigned char *buf;
	long flen;
	uint64_t shoff, fooaddr = 0, foosz = 0, baraddr = 0, barsz = 0;
	uint64_t shstr_off, shstr_sz, debugstr_off = 0, debugstr_sz = 0;
	uint16_t shentsz, shnum, shstrndx;
	int i, foundfoo, foundbar;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	if(fseek(f, 0, SEEK_END) != 0 || (flen = ftell(f)) < 64 ||
	   fseek(f, 0, SEEK_SET) != 0){
		fclose(f);
		return 0;
	}
	buf = malloc((size_t)flen);
	if(!buf || fread(buf, 1, (size_t)flen, f) != (size_t)flen){
		free(buf);
		fclose(f);
		return 0;
	}
	fclose(f);
	if(memcmp(buf, "\177ELF", 4) != 0 || buf[4] != 2 || buf[5] != 1){
		free(buf);
		return 0;
	}
	shoff = elfle64(buf + 40);
	shentsz = elfle16(buf + 58);
	shnum = elfle16(buf + 60);
	shstrndx = elfle16(buf + 62);
	if(shentsz < 64 || shoff > (uint64_t)flen ||
	   shnum > ((uint64_t)flen - shoff) / shentsz || shstrndx >= shnum){
		free(buf);
		return 0;
	}
	{
		const unsigned char *shstr = buf + shoff + (uint64_t)shstrndx * shentsz;
		shstr_off = elfle64(shstr + 24);
		shstr_sz = elfle64(shstr + 32);
		if(shstr_off > (uint64_t)flen || shstr_sz > (uint64_t)flen - shstr_off){
			free(buf);
			return 0;
		}
	}
	foundfoo = foundbar = 0;
	for(i = 0; i < shnum; i++){
		const unsigned char *sh = buf + shoff + (uint64_t)i * shentsz;
		uint64_t symoff, symsz, entsz, stroff, strsz, j;
		uint32_t link, section_name = elfle32(sh);
		const char *secname;

		if(section_name >= shstr_sz)
			continue;
		secname = (const char *)(buf + shstr_off + section_name);
		if(!memchr(secname, 0, (size_t)(shstr_sz - section_name)))
			continue;
		if(strcmp(secname, ".debug_str") == 0){
			debugstr_off = elfle64(sh + 24);
			debugstr_sz = elfle64(sh + 32);
			if(debugstr_off > (uint64_t)flen || debugstr_sz > (uint64_t)flen - debugstr_off){
				free(buf);
				return 0;
			}
		}

		if(elfle32(sh + 4) != 2) /* SHT_SYMTAB */
			continue;
		link = elfle32(sh + 40);
		if(link >= shnum)
			continue;
		symoff = elfle64(sh + 24);
		symsz = elfle64(sh + 32);
		entsz = elfle64(sh + 56);
		{
			const unsigned char *strsh = buf + shoff + (uint64_t)link * shentsz;
			stroff = elfle64(strsh + 24);
			strsz = elfle64(strsh + 32);
		}
		if(entsz < 24 || symoff > (uint64_t)flen || symsz > (uint64_t)flen - symoff ||
		   stroff > (uint64_t)flen || strsz > (uint64_t)flen - stroff)
			continue;
		for(j = 1; j < symsz / entsz; j++){
			const unsigned char *sym = buf + symoff + j * entsz;
			uint32_t nameoff = elfle32(sym);
			const char *name;
			uint64_t value, size;

			if(nameoff >= strsz)
				continue;
			name = (const char *)(buf + stroff + nameoff);
			if(!memchr(name, 0, (size_t)(strsz - nameoff)))
				continue;
			value = elfle64(sym + 8);
			size = elfle64(sym + 16);
			if(strcmp(name, "foo") == 0){
				foundfoo = 1; fooaddr = value; foosz = size;
			}else if(strcmp(name, "bar") == 0){
				foundbar = 1; baraddr = value; barsz = size;
			}
		}
	}
	/* The linker emits one DWARF subprogram DIE for this alias group,
	 * under canonical name "bar" (lexically before "foo"). */
	i = debugstr_sz != 0 && elfstrhas(buf, debugstr_off, debugstr_sz, "bar") &&
		!elfstrhas(buf, debugstr_off, debugstr_sz, "foo");
	free(buf);
	return foundfoo && foundbar && fooaddr == baraddr && foosz == barsz && foosz > 0 && i;
}

static int
endswith(const char *s, const char *suf)
{
	size_t ns, nf;

	ns = strlen(s);
	nf = strlen(suf);
	return ns >= nf && !strcmp(s + ns - nf, suf);
}

static void
print_log_head(const char *path)
{
	char buf[4096], *line, *next;
	int lines;

	if(tr_readfile(path, buf, sizeof buf) <= 0)
		return;
	for(line = buf, lines = 0; line && lines < 5; lines++){
		next = strchr(line, '\n');
		if(next)
			*next++ = 0;
		printf("    %s\n", line);
		line = next;
	}
}

static int
filecontains(const char *path, const char *needle)
{
	FILE *f;
	char buf[4096];
	size_t i, n, keep, want;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	want = strlen(needle);
	keep = 0;
	while((n = fread(buf + keep, 1, sizeof buf - keep, f)) != 0){
		n += keep;
		for(i = 0; i + want <= n; i++)
			if(memcmp(buf + i, needle, want) == 0){
				fclose(f);
				return 1;
			}
		keep = want > 1 && n >= want - 1 ? want - 1 : n;
		memmove(buf, buf + n - keep, keep);
	}
	fclose(f);
	return 0;
}

static int
c11_features(const char *path)
{
	char buf[65536];

	if(tr_readfile(path, buf, sizeof buf) <= 0)
		return 0;
	return tr_contains(buf, "_Generic") || tr_contains(buf, "_Static_assert")
	    || tr_contains(buf, "_Alignof") || tr_contains(buf, "_Noreturn");
}

static int
parse_diag_std(const char *path, char *stdbuf, size_t cap)
{
	char line[256];
	FILE *f;
	char *p, *d;

	stdbuf[0] = 0;
	f = fopen(path, "r");
	if(!f)
		return 0;
	if(!fgets(line, sizeof line, f)){
		fclose(f);
		return 0;
	}
	fclose(f);
	/* First line: slash-star std: NAME … (8 chars before NAME). */
	if(strncmp(line, "/* std: ", 8) != 0)
		return 0;
	p = line + 8;
	d = stdbuf;
	while(*p && *p != ' ' && *p != '*' && *p != '/'){
		if((size_t)(d - stdbuf) + 1 >= cap)
			break;
		*d++ = *p++;
	}
	*d = 0;
	return stdbuf[0] != 0;
}

static int
stem_name(char *out, size_t cap, const char *fname, size_t strip)
{
	size_t n;

	n = strlen(fname);
	if(n <= strip || n - strip >= cap)
		return 0;
	memcpy(out, fname, n - strip);
	out[n - strip] = 0;
	return 1;
}

static int
run_program(const char *alefc, const char *work, const char *name,
    const char *std, char *const *srcs, int nsrc, int *status, int *count)
{
	char bin[TR_MaxPath], log[TR_MaxPath], stdarg[64];
	char *av[32];
	int ac, rc, i;

	(*count)++;
	if(!tr_join3(bin, sizeof bin, work, "/", name)
	|| !tr_join(log, sizeof log, bin, ".log")){
		*status = 1;
		return 1;
	}
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-6";
	if(std && std[0]){
		if(!tr_join(stdarg, sizeof stdarg, "-std=", std)){
			*status = 1;
			return 1;
		}
		av[ac++] = stdarg;
	}
	av[ac++] = "-o";
	av[ac++] = bin;
	for(i = 0; i < nsrc; i++)
		av[ac++] = srcs[i];
	av[ac] = NULL;
	if(tr_run_timeout(av, &rc, log, 20) != 0 || rc != 0){
		printf("FAIL (compile): %s\n", name);
		print_log_head(log);
		*status = 1;
		return 1;
	}
	if(std == NULL && strcmp(name, "weak-alias") == 0 && !check_alias_symbols(bin)){
		printf("FAIL (ELF alias ranges): %s\n", name);
		*status = 1;
		return 1;
	}
	if(std == NULL && strcmp(name, "atexit-handler") == 0 &&
	   filecontains(bin, "libtsan.so")){
		printf("FAIL (spurious ThreadSanitizer dependency): %s\n", name);
		*status = 1;
		return 1;
	}
	av[0] = bin;
	av[1] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0){
		printf("FAIL (exit %d): %s\n", rc, name);
		*status = 1;
		return 1;
	}
	printf("ok: %s\n", name);
	return 1;
}

/*
 * R1 and similar: exercise the C99 text backend (alefc -o .c → cc), not
 * only `-6`. Only programs known to round-trip through cemit (no
 * bitfields / labels cemit still stubs).
 */
static int
run_cemit_program(const char *alefc, const char *work, const char *name,
    const char *src, int *status, int *count)
{
	char cpath[TR_MaxPath], bin[TR_MaxPath], log[TR_MaxPath];
	char *av[16];
	int ac, rc;
	const char *cc;

	(*count)++;
	if(!tr_join3(cpath, sizeof cpath, work, "/", name)
	|| strlen(cpath) + 3 > sizeof cpath
	|| !tr_join3(bin, sizeof bin, work, "/", name)
	|| strlen(bin) + 5 > sizeof bin
	|| !tr_join(log, sizeof log, bin, ".cemit.log")){
		*status = 1;
		return 1;
	}
	strcat(cpath, ".c");
	strcat(bin, ".c99");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-o";
	av[ac++] = cpath;
	av[ac++] = (char *)src;
	av[ac] = NULL;
	if(tr_run_timeout(av, &rc, log, 20) != 0 || rc != 0){
		printf("FAIL (cemit): %s\n", name);
		print_log_head(log);
		*status = 1;
		return 1;
	}
	cc = getenv("CC");
	if(cc == NULL || !cc[0])
		cc = "cc";
	ac = 0;
	av[ac++] = (char *)cc;
	av[ac++] = "-std=c99";
	av[ac++] = "-o";
	av[ac++] = bin;
	av[ac++] = cpath;
	av[ac] = NULL;
	if(tr_run_timeout(av, &rc, log, 20) != 0 || rc != 0){
		printf("FAIL (cemit cc): %s\n", name);
		print_log_head(log);
		*status = 1;
		return 1;
	}
	av[0] = bin;
	av[1] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0){
		printf("FAIL (cemit exit %d): %s\n", rc, name);
		*status = 1;
		return 1;
	}
	printf("ok: %s (cemit)\n", name);
	return 1;
}

int
main(int argc, char **argv)
{
	const char *alefc;
	char work[TR_MaxPath], srcdir[TR_MaxPath], diagsrc[TR_MaxPath];
	char linkdir[TR_MaxPath], src[TR_MaxPath], name[256];
	char *stds[] = { "c11", "c17", "gnu11", "gnu99", "c99" };
	int status = 0, n = 0, nd = 0, i;
	DIR *d;
	struct dirent *e;

	if(argc < 2){
		fprintf(stderr, "usage: %s <path-to-alefc>\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	tr_copy(srcdir, sizeof srcdir, "tests/c99");
	tr_copy(linkdir, sizeof linkdir, "tests/c99/link");
	tr_copy(diagsrc, sizeof diagsrc, "tests/c99-diag");
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-c99") != 0)
		return 2;

	d = opendir(srcdir);
	if(d){
		while((e = readdir(d)) != NULL){
			char *srcs[1];
			if(!endswith(e->d_name, ".c"))
				continue;
			if(!stem_name(name, sizeof name, e->d_name, 2)
			|| !tr_join3(src, sizeof src, srcdir, "/", e->d_name)){
				status = 1;
				continue;
			}
			srcs[0] = src;
			run_program(alefc, work, name, NULL, srcs, 1, &status, &n);
		}
		closedir(d);
	}

	d = opendir(linkdir);
	if(d){
		while((e = readdir(d)) != NULL){
			char a[TR_MaxPath], b[TR_MaxPath], base[256];
			char *srcs[2];
			if(!endswith(e->d_name, "-a.c"))
				continue;
			if(!stem_name(base, sizeof base, e->d_name, 4)){
				status = 1;
				continue;
			}
			if(!tr_join3(a, sizeof a, linkdir, "/", base)
			|| strlen(a) + 5 > sizeof a
			|| !tr_join3(b, sizeof b, linkdir, "/", base)
			|| strlen(b) + 5 > sizeof b
			|| strlen(base) + 6 > sizeof name){
				status = 1;
				continue;
			}
			strcat(a, "-a.c");
			strcat(b, "-b.c");
			strcpy(name, "link-");
			strcat(name, base);
			srcs[0] = a;
			srcs[1] = b;
			run_program(alefc, work, name, NULL, srcs, 2, &status, &n);
		}
		closedir(d);
	}

	for(i = 0; i < 5; i++){
		const char *std = stds[i];
		d = opendir(srcdir);
		if(!d)
			continue;
		while((e = readdir(d)) != NULL){
			char *srcs[1];
			char stem[256];
			if(!endswith(e->d_name, ".c"))
				continue;
			if(!tr_join3(src, sizeof src, srcdir, "/", e->d_name)){
				status = 1;
				continue;
			}
			if(!strcmp(std, "c99") && c11_features(src))
				continue;
			if(!stem_name(stem, sizeof stem, e->d_name, 2)
			|| strlen(stem) + strlen(std) + 2 > sizeof name){
				status = 1;
				continue;
			}
			strcpy(name, stem);
			strcat(name, "@");
			strcat(name, std);
			srcs[0] = src;
			run_program(alefc, work, name, std, srcs, 1, &status, &n);
		}
		closedir(d);
	}

	/* C-emit round-trips (R1 blob aggregate initializers, …). */
	{
		static const char *cemit_ok[] = {
			"global-struct-init",
			NULL,
		};
		int i;
		char src[TR_MaxPath];

		for(i = 0; cemit_ok[i]; i++){
			if(!tr_join3(src, sizeof src, srcdir, "/", cemit_ok[i])
			|| strlen(src) + 3 > sizeof src){
				status = 1;
				continue;
			}
			strcat(src, ".c");
			run_cemit_program(alefc, work, cemit_ok[i], src, &status, &n);
		}
	}

	d = opendir(diagsrc);
	if(d){
		while((e = readdir(d)) != NULL){
			char log[TR_MaxPath], obj[TR_MaxPath], srcpath[TR_MaxPath];
			char stdbuf[32], stdarg[64];
			char *av[16];
			int ac, got;
			if(!endswith(e->d_name, ".c"))
				continue;
			nd++;
			n++;
			if(!stem_name(name, sizeof name, e->d_name, 2)
			|| !tr_join3(srcpath, sizeof srcpath, diagsrc, "/", e->d_name)
			|| !tr_join3(log, sizeof log, work, "/", name)
			|| strlen(log) + 5 > sizeof log
			|| !tr_join3(obj, sizeof obj, work, "/", name)
			|| strlen(obj) + 3 > sizeof obj){
				status = 1;
				continue;
			}
			strcat(log, ".log");
			strcat(obj, ".o");
			parse_diag_std(srcpath, stdbuf, sizeof stdbuf);
			ac = 0;
			av[ac++] = (char *)alefc;
			av[ac++] = "-6";
			av[ac++] = "-c";
			if(stdbuf[0]){
				if(!tr_join(stdarg, sizeof stdarg, "-std=", stdbuf)){
					status = 1;
					continue;
				}
				av[ac++] = stdarg;
			}
			av[ac++] = "-o";
			av[ac++] = obj;
			av[ac++] = srcpath;
			av[ac] = NULL;
			tr_run_timeout(av, &got, log, 20);
			if(got == 0){
				printf("FAIL (accepted invalid input): %s\n", name);
				print_log_head(log);
				status = 1;
			}else if(filecontains(log, "terminated by signal")){
				printf("FAIL (crashed on invalid input): %s\n", name);
				print_log_head(log);
				status = 1;
			}else
				printf("ok (rejected): %s\n", name);
		}
		closedir(d);
	}

	tr_rmtree(work);
	printf("%d c99 programs checked (%d diagnostic)\n", n, nd);
	return status;
}
