/* Link tests: alefc -6 -c + alef-ld (tests/link).
 * Replaces tests/run-link-tests.sh
 *
 * Usage: run_link_tests <alefc> <alef-ld> <alefinc> [sysinc-dir]
 */
#include "util.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char srcdir[] = "tests/link";
static const char expdir[] = "tests/link/expected";

static uint16_t
le16(const unsigned char *p)
{
	return (uint16_t)p[0] | (uint16_t)p[1] << 8;
}

static uint32_t
le32(const unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
		(uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t
le64(const unsigned char *p)
{
	return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32;
}

/* Check the invariant that caught vix's termkey_interpret_csi bug: every
 * defined symbol's [st_value, st_value+st_size) must fit in the section named
 * by st_shndx.  Parse ELF directly so this regression test does not depend on
 * readelf's output format or even on binutils being installed. */
static int
check_symbol_ranges(const char *path, char *why, size_t whysz)
{
	FILE *f;
	unsigned char *buf;
	long flen;
	uint64_t shoff;
	uint16_t shentsz, shnum;
	int i, foundsymtab;

	f = fopen(path, "rb");
	if(!f){
		snprintf(why, whysz, "cannot open ELF");
		return 0;
	}
	if(fseek(f, 0, SEEK_END) != 0 || (flen = ftell(f)) < 64 ||
	   fseek(f, 0, SEEK_SET) != 0){
		fclose(f);
		snprintf(why, whysz, "cannot size ELF");
		return 0;
	}
	buf = malloc((size_t)flen);
	if(!buf || fread(buf, 1, (size_t)flen, f) != (size_t)flen){
		free(buf);
		fclose(f);
		snprintf(why, whysz, "cannot read ELF");
		return 0;
	}
	fclose(f);
	if(memcmp(buf, "\177ELF", 4) != 0 || buf[4] != 2 || buf[5] != 1){
		free(buf);
		snprintf(why, whysz, "not little-endian ELF64");
		return 0;
	}
	shoff = le64(buf + 40);
	shentsz = le16(buf + 58);
	shnum = le16(buf + 60);
	if(shentsz < 64 || shoff > (uint64_t)flen ||
	   (uint64_t)shnum > ((uint64_t)flen - shoff) / shentsz){
		free(buf);
		snprintf(why, whysz, "invalid section table");
		return 0;
	}
	foundsymtab = 0;
	for(i = 0; i < shnum; i++){
		const unsigned char *sh = buf + shoff + (uint64_t)i * shentsz;
		uint32_t type = le32(sh + 4), link;
		uint64_t off, sz, entsz, n, j;

		if(type != 2) /* SHT_SYMTAB */
			continue;
		foundsymtab = 1;
		off = le64(sh + 24); sz = le64(sh + 32); entsz = le64(sh + 56);
		link = le32(sh + 40);
		if(entsz < 24 || off > (uint64_t)flen || sz > (uint64_t)flen - off ||
		   link >= shnum){
			free(buf);
			snprintf(why, whysz, "invalid symbol table");
			return 0;
		}
		n = sz / entsz;
		for(j = 1; j < n; j++){
			const unsigned char *sym = buf + off + j * entsz;
			uint16_t ndx = le16(sym + 6);
			uint64_t val = le64(sym + 8), size = le64(sym + 16);
			const unsigned char *target;
			uint64_t addr, targetsz;

			if(ndx == 0 || ndx >= 0xff00 || ndx >= shnum)
				continue;
			target = buf + shoff + (uint64_t)ndx * shentsz;
			addr = le64(target + 16); targetsz = le64(target + 32);
			if(val < addr || val - addr > targetsz || size > targetsz - (val - addr)){
				free(buf);
				snprintf(why, whysz, "symbol %llu lies outside section %u",
					(unsigned long long)j, (unsigned)ndx);
				return 0;
			}
		}
	}
	if(!foundsymtab){
		free(buf);
		snprintf(why, whysz, "missing symbol table");
		return 0;
	}
	free(buf);
	return 1;
}

static int
endswith(const char *s, const char *suf)
{
	size_t ns, nf;

	ns = strlen(s);
	nf = strlen(suf);
	return ns >= nf && !strcmp(s + ns - nf, suf);
}

static int
has_prefix_underscore(const char *fname, const char *name)
{
	size_t n;

	n = strlen(name);
	return strncmp(fname, name, n) == 0 && fname[n] == '_' && fname[n + 1] != 0;
}

static void
sort_names(char names[][256], int n)
{
	int i, j;
	char tmp[256];

	for(i = 0; i < n - 1; i++){
		for(j = i + 1; j < n; j++){
			if(strcmp(names[i], names[j]) > 0){
				tr_copy(tmp, sizeof tmp, names[i]);
				tr_copy(names[i], sizeof names[i], names[j]);
				tr_copy(names[j], sizeof names[j], tmp);
			}
		}
	}
}

static int
collect_sources(const char *name, char names[][256], int max)
{
	DIR *d;
	struct dirent *e;
	int n = 0;

	d = opendir(srcdir);
	if(!d)
		return -1;
	while((e = readdir(d)) != NULL){
		if(!endswith(e->d_name, ".l"))
			continue;
		if(!has_prefix_underscore(e->d_name, name))
			continue;
		if(n >= max){
			closedir(d);
			return -1;
		}
		tr_copy(names[n], 256, e->d_name);
		n++;
	}
	closedir(d);
	sort_names(names, n);
	return n;
}

int
main(int argc, char **argv)
{
	const char *alefc, *alefld, *alefinc, *sysinc;
	char work[TR_MaxPath], exppath[TR_MaxPath];
	char names[32][256], objs[32][TR_MaxPath];
	char src[TR_MaxPath], obj[TR_MaxPath], bin[TR_MaxPath];
	char log[TR_MaxPath], logbuf[8192], mark[TR_MaxPath];
	char *av[32];
	DIR *d;
	struct dirent *e;
	int status = 0, ran = 0, total = 0, i, nsrc, st, want, got;

	if(argc < 4 || argc > 5){
		fprintf(stderr, "usage: %s <alefc> <alef-ld> <alefinc> [sysinc-dir]\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefld = argv[2];
	alefinc = argv[3];
	sysinc = (argc >= 5 && argv[4][0]) ? argv[4] : NULL;

	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-link") != 0)
		return 2;
	tr_setenv("ALEFINC", alefinc);
	if(sysinc)
		tr_setenv("ALEF_SYSINC", sysinc);

	d = opendir(expdir);
	if(!d){
		tr_rmtree(work);
		return 2;
	}
	while((e = readdir(d)) != NULL){
		char name[256];
		size_t nlen;
		int nobj, compile_ok, archive;

		if(!endswith(e->d_name, ".exit"))
			continue;
		total++;
		nlen = strlen(e->d_name) - 5;
		if(nlen >= sizeof name)
			continue;
		memcpy(name, e->d_name, nlen);
		name[nlen] = 0;

		nsrc = collect_sources(name, names, 32);
		if(nsrc <= 0){
			printf("SKIP (no source): %s\n", name);
			status = 1;
			continue;
		}
		ran++;
		nobj = 0;
		compile_ok = 1;
		if(!tr_join(log, sizeof log, work, "/compile.log"))
			compile_ok = 0;
		for(i = 0; compile_ok && i < nsrc; i++){
			char base[256];

			if(!tr_join3(src, sizeof src, srcdir, "/", names[i])){
				compile_ok = 0;
				break;
			}
			nlen = strlen(names[i]) - 2;
			memcpy(base, names[i], nlen);
			base[nlen] = 0;
			if(!tr_join3(obj, sizeof obj, work, "/", base)
			|| !tr_join(objs[nobj], sizeof objs[nobj], obj, ".o")){
				compile_ok = 0;
				break;
			}
			av[0] = (char *)alefc;
			av[1] = "-6";
			av[2] = "-o";
			av[3] = objs[nobj];
			av[4] = "-c";
			av[5] = src;
			av[6] = NULL;
			if(tr_run(av, &st, log) != 0 || st != 0){
				printf("FAIL (compile): %s (%s)\n", name, names[i]);
				if(tr_readfile(log, logbuf, sizeof logbuf) > 0)
					fputs(logbuf, stdout);
				status = 1;
				compile_ok = 0;
				break;
			}
			nobj++;
		}
		if(!compile_ok || nobj == 0)
			continue;

		if(!tr_join3(bin, sizeof bin, work, "/", name))
			continue;
		if(!tr_join(log, sizeof log, work, "/link.log"))
			continue;
		if(!tr_join3(mark, sizeof mark, srcdir, "/", name)
		|| strlen(mark) + 9 > sizeof mark){
			status = 1;
			continue;
		}
		strcat(mark, ".archive");
		archive = tr_isfile(mark);

		if(archive){
			char arpath[TR_MaxPath];
			int na, ai;

			if(!tr_join3(arpath, sizeof arpath, work, "/", name)
			|| strlen(arpath) + 3 > sizeof arpath){
				status = 1;
				continue;
			}
			strcat(arpath, ".a");
			na = 0;
			av[na++] = "ar";
			av[na++] = "rc";
			av[na++] = arpath;
			for(ai = 1; ai < nobj; ai++)
				av[na++] = objs[ai];
			av[na] = NULL;
			if(tr_run(av, &st, "/dev/null") != 0 || st != 0){
				printf("FAIL (link): %s\n", name);
				status = 1;
				continue;
			}
			av[0] = "ranlib";
			av[1] = arpath;
			av[2] = NULL;
			tr_run(av, &st, "/dev/null");

			av[0] = (char *)alefld;
			av[1] = "-o";
			av[2] = bin;
			av[3] = objs[0];
			av[4] = arpath;
			av[5] = NULL;
			if(tr_run(av, &st, log) != 0 || st != 0){
				printf("FAIL (link): %s\n", name);
				if(tr_readfile(log, logbuf, sizeof logbuf) > 0)
					fputs(logbuf, stdout);
				status = 1;
				continue;
			}
		}else{
			int na = 0;

			av[na++] = (char *)alefld;
			av[na++] = "-o";
			av[na++] = bin;
			for(i = 0; i < nobj; i++)
				av[na++] = objs[i];
			av[na] = NULL;
			if(tr_run(av, &st, log) != 0 || st != 0){
				printf("FAIL (link): %s\n", name);
				if(tr_readfile(log, logbuf, sizeof logbuf) > 0)
					fputs(logbuf, stdout);
				status = 1;
				continue;
			}
		}

		av[0] = bin;
		av[1] = NULL;
		if(tr_run(av, &got, NULL) != 0){
			printf("FAIL (run): %s\n", name);
			status = 1;
			continue;
		}
		if(!tr_join3(exppath, sizeof exppath, expdir, "/", name)
		|| strlen(exppath) + 6 > sizeof exppath){
			status = 1;
			continue;
		}
		strcat(exppath, ".exit");
		if(!tr_read_exit(exppath, &want)){
			printf("FAIL (bad expect): %s\n", name);
			status = 1;
			continue;
		}
		if(got != want){
			printf("FAIL: %s (exit %d, want %d)\n", name, got, want);
			status = 1;
		}else if(!check_symbol_ranges(bin, logbuf, sizeof logbuf)){
			printf("FAIL (ELF symbols): %s (%s)\n", name, logbuf);
			status = 1;
		}else
			printf("ok: %s\n", name);
	}
	closedir(d);
	tr_rmtree(work);
	printf("%d/%d link tests checked\n", ran, total);
	return status;
}
