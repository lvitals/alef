/* Host-side checks for bare/layout images.
 * Built with $(CC) only — no wc/od/hex/sort/cut. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

static int
hexval(int c)
{
	if(c >= '0' && c <= '9') return c - '0';
	if(c >= 'a' && c <= 'f') return c - 'a' + 10;
	if(c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

/* Decode even-length hex string into buf; returns byte count or -1. */
static int
decode_hex(const char *s, unsigned char *buf, int cap)
{
	int n, hi, lo;

	n = 0;
	while(*s){
		while(isspace((unsigned char)*s))
			s++;
		if(!*s)
			break;
		hi = hexval(*s++);
		if(hi < 0 || !*s)
			return -1;
		lo = hexval(*s++);
		if(lo < 0)
			return -1;
		if(n >= cap)
			return -1;
		buf[n++] = (unsigned char)((hi << 4) | lo);
	}
	return n;
}

static int
filesize(FILE *f, long *out)
{
	long n;

	if(fseek(f, 0, SEEK_END) != 0)
		return -1;
	n = ftell(f);
	if(n < 0)
		return -1;
	*out = n;
	return 0;
}

/* romram <image>: size >= 0x8002 and bytes at 0x8000 are 5a 5a. */
static int
check_romram(const char *path)
{
	FILE *f;
	long n;
	unsigned char b[2];

	f = fopen(path, "rb");
	if(!f){
		perror(path);
		return 1;
	}
	if(filesize(f, &n) != 0){
		fclose(f);
		fprintf(stderr, "%s: seek failed\n", path);
		return 1;
	}
	if(n < 0x8002L){
		fclose(f);
		fprintf(stderr, "%s: size %ld, want >= 0x8002\n", path, n);
		return 1;
	}
	if(fseek(f, 0x8000L, SEEK_SET) != 0 || fread(b, 1, 2, f) != 2){
		fclose(f);
		fprintf(stderr, "%s: read at 0x8000 failed\n", path);
		return 1;
	}
	fclose(f);
	if(b[0] != 0x5a || b[1] != 0x5a){
		fprintf(stderr, "%s: at 0x8000 got %02x %02x, want 5a 5a\n",
			path, b[0], b[1]);
		return 1;
	}
	return 0;
}

/* prefix <a> <b> <nbytes> */
static int
check_prefix(const char *pa, const char *pb, long nbytes)
{
	FILE *fa, *fb;
	long i;
	int ca, cb;

	fa = fopen(pa, "rb");
	fb = fopen(pb, "rb");
	if(!fa || !fb){
		if(fa) fclose(fa);
		if(fb) fclose(fb);
		fprintf(stderr, "cannot open %s or %s\n", pa, pb);
		return 1;
	}
	for(i = 0; i < nbytes; i++){
		ca = fgetc(fa);
		cb = fgetc(fb);
		if(ca < 0 || cb < 0 || ca != cb){
			fclose(fa);
			fclose(fb);
			fprintf(stderr, "prefix differ at offset %ld\n", i);
			return 1;
		}
	}
	fclose(fa);
	fclose(fb);
	return 0;
}

/* at <file> <offset> <hexbytes> — compare file[offset..] to decoded hex. */
static int
check_at(const char *path, long off, const char *hex)
{
	FILE *f;
	unsigned char want[64], got[64];
	int n, i;
	long sz;

	n = decode_hex(hex, want, (int)sizeof want);
	if(n <= 0){
		fprintf(stderr, "bad hex '%s'\n", hex);
		return 1;
	}
	f = fopen(path, "rb");
	if(!f){
		perror(path);
		return 1;
	}
	if(filesize(f, &sz) != 0 || sz < off + n){
		fclose(f);
		fprintf(stderr, "%s: too short for offset %ld + %d\n", path, off, n);
		return 1;
	}
	if(fseek(f, off, SEEK_SET) != 0 || (int)fread(got, 1, (size_t)n, f) != n){
		fclose(f);
		fprintf(stderr, "%s: read failed\n", path);
		return 1;
	}
	fclose(f);
	for(i = 0; i < n; i++)
		if(got[i] != want[i]){
			fprintf(stderr, "%s: at %ld+%d got %02x want %02x\n",
				path, off, i, got[i], want[i]);
			return 1;
		}
	return 0;
}

/* same <a> <b> — identical file contents. */
static int
check_same(const char *pa, const char *pb)
{
	FILE *fa, *fb;
	int ca, cb;

	fa = fopen(pa, "rb");
	fb = fopen(pb, "rb");
	if(!fa || !fb){
		if(fa) fclose(fa);
		if(fb) fclose(fb);
		fprintf(stderr, "cannot open %s or %s\n", pa, pb);
		return 1;
	}
	for(;;){
		ca = fgetc(fa);
		cb = fgetc(fb);
		if(ca != cb){
			fclose(fa);
			fclose(fb);
			fprintf(stderr, "%s and %s differ\n", pa, pb);
			return 1;
		}
		if(ca < 0)
			break;
	}
	fclose(fa);
	fclose(fb);
	return 0;
}

/* nodynamic <elf>: fail if ELF64 has a PT_DYNAMIC program header. */
static int
check_nodynamic(const char *path)
{
	FILE *f;
	unsigned char ehdr[64];
	unsigned char phdr[56];
	uint64_t phoff;
	unsigned short phentsize, phnum, i;
	unsigned int type;

	f = fopen(path, "rb");
	if(!f){
		perror(path);
		return 1;
	}
	if(fread(ehdr, 1, 64, f) != 64){
		fclose(f);
		fprintf(stderr, "%s: short ELF header\n", path);
		return 1;
	}
	if(ehdr[0] != 0x7f || ehdr[1] != 'E' || ehdr[2] != 'L' || ehdr[3] != 'F'){
		fclose(f);
		fprintf(stderr, "%s: not ELF\n", path);
		return 1;
	}
	if(ehdr[4] != 2){	/* ELFCLASS64 */
		fclose(f);
		fprintf(stderr, "%s: not ELF64\n", path);
		return 1;
	}
	phoff = (uint64_t)ehdr[32] | ((uint64_t)ehdr[33] << 8) |
		((uint64_t)ehdr[34] << 16) | ((uint64_t)ehdr[35] << 24) |
		((uint64_t)ehdr[36] << 32) | ((uint64_t)ehdr[37] << 40) |
		((uint64_t)ehdr[38] << 48) | ((uint64_t)ehdr[39] << 56);
	phentsize = (unsigned short)(ehdr[54] | (ehdr[55] << 8));
	phnum = (unsigned short)(ehdr[56] | (ehdr[57] << 8));
	if(phentsize < 4 || phentsize > sizeof phdr){
		fclose(f);
		fprintf(stderr, "%s: bad phentsize\n", path);
		return 1;
	}
	for(i = 0; i < phnum; i++){
		if(fseek(f, (long)(phoff + (uint64_t)i * phentsize), SEEK_SET) != 0 ||
		   fread(phdr, 1, phentsize, f) != phentsize){
			fclose(f);
			fprintf(stderr, "%s: phdr read failed\n", path);
			return 1;
		}
		type = (unsigned int)(phdr[0] | (phdr[1] << 8) | (phdr[2] << 16) | (phdr[3] << 24));
		if(type == 2){	/* PT_DYNAMIC */
			fclose(f);
			fprintf(stderr, "%s: has PT_DYNAMIC\n", path);
			return 1;
		}
	}
	fclose(f);
	return 0;
}

int
main(int argc, char **argv)
{
	if(argc == 3 && strcmp(argv[1], "romram") == 0)
		return check_romram(argv[2]);
	if(argc == 5 && strcmp(argv[1], "prefix") == 0)
		return check_prefix(argv[2], argv[3], atol(argv[4]));
	if(argc == 5 && strcmp(argv[1], "at") == 0)
		return check_at(argv[2], atol(argv[3]), argv[4]);
	if(argc == 4 && strcmp(argv[1], "same") == 0)
		return check_same(argv[2], argv[3]);
	if(argc == 3 && strcmp(argv[1], "nodynamic") == 0)
		return check_nodynamic(argv[2]);
	fprintf(stderr,
		"usage: %s romram <image>\n"
		"       %s prefix <a> <b> <nbytes>\n"
		"       %s at <file> <offset> <hexbytes>\n"
		"       %s same <a> <b>\n"
		"       %s nodynamic <elf>\n",
		argv[0], argv[0], argv[0], argv[0], argv[0]);
	return 2;
}
