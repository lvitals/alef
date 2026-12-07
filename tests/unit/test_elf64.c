/*
 * First real brick of the native amd64 backend (see the project's
 * plan for "backend nativo real": eliminate the alefc->cc dependency
 * entirely). Validates objfmt/elf64.c in complete isolation, before
 * any instruction selection exists: hand-assembles the smallest
 * possible amd64 program (`exit(42)` via a raw `syscall`, no libc,
 * no _start prologue needed since exit() never returns) and confirms
 * the ELF64 file elf64write() produces is one the real Linux kernel
 * will actually execve() and run - proof the byte layout is correct,
 * independent of anything the compiler itself has generated yet.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../objfmt/elf64.h"

static int failures = 0;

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

static void
elfput64(unsigned char *p, uint64_t v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
	p[4] = (unsigned char)(v >> 32);
	p[5] = (unsigned char)(v >> 40);
	p[6] = (unsigned char)(v >> 48);
	p[7] = (unsigned char)(v >> 56);
}

static void
expect(int cond, const char *what)
{
	if(!cond){
		fprintf(stderr, "FAIL: %s\n", what);
		failures++;
	}
}

/* Verify the ELF advertises exactly one RW, non-executable GNU stack. */
static int
check_noexec_stack(const char *path)
{
	FILE *f;
	unsigned char ehdr[64], phdr[56];
	long flen;
	uint64_t phoff;
	uint16_t phentsz, phnum;
	int i, found;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	if(fseek(f, 0, SEEK_END) != 0 || (flen = ftell(f)) < (long)sizeof ehdr ||
	   fseek(f, 0, SEEK_SET) != 0 || fread(ehdr, 1, sizeof ehdr, f) != sizeof ehdr){
		fclose(f);
		return 0;
	}
	phoff = elfle64(ehdr + 32);
	phentsz = elfle16(ehdr + 54);
	phnum = elfle16(ehdr + 56);
	if(phentsz < sizeof phdr || phoff > (uint64_t)flen ||
	   phnum > ((uint64_t)flen - phoff) / phentsz){
		fclose(f);
		return 0;
	}
	found = 0;
	for(i = 0; i < phnum; i++){
		if(fseek(f, (long)(phoff + (uint64_t)i * phentsz), SEEK_SET) != 0 ||
		   fread(phdr, 1, sizeof phdr, f) != sizeof phdr){
			fclose(f);
			return 0;
		}
		if(elfle32(phdr) != 0x6474e551) /* PT_GNU_STACK */
			continue;
		if(found || (elfle32(phdr + 4) & 1) != 0 ||
		   (elfle32(phdr + 4) & 6) != 6){
			fclose(f);
			return 0;
		}
		found = 1;
	}
	fclose(f);
	return found;
}

static int
check_dynamic_headers(const char *path)
{
	FILE *f;
	unsigned char ehdr[64], phdr[56];
	long flen;
	uint64_t phoff, dynoff = 0, dynsz = 0, relrooff = 0, relrosz = 0;
	uint16_t phentsz, phnum;
	int i, dynamic, relro, stack;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	if(fseek(f, 0, SEEK_END) != 0 || (flen = ftell(f)) < (long)sizeof ehdr ||
	   fseek(f, 0, SEEK_SET) != 0 || fread(ehdr, 1, sizeof ehdr, f) != sizeof ehdr){
		fclose(f);
		return 0;
	}
	phoff = elfle64(ehdr + 32);
	phentsz = elfle16(ehdr + 54);
	phnum = elfle16(ehdr + 56);
	if(phentsz < sizeof phdr || phoff > (uint64_t)flen ||
	   phnum > ((uint64_t)flen - phoff) / phentsz){
		fclose(f);
		return 0;
	}
	dynamic = relro = stack = 0;
	for(i = 0; i < phnum; i++){
		uint32_t type, flags;

		if(fseek(f, (long)(phoff + (uint64_t)i * phentsz), SEEK_SET) != 0 ||
		   fread(phdr, 1, sizeof phdr, f) != sizeof phdr){
			fclose(f);
			return 0;
		}
		type = elfle32(phdr);
		flags = elfle32(phdr + 4);
		if(type == 2){ /* PT_DYNAMIC */
			dynamic++;
			dynoff = elfle64(phdr + 8);
			dynsz = elfle64(phdr + 32);
		}else if(type == 0x6474e552){ /* PT_GNU_RELRO */
			relro++;
			relrooff = elfle64(phdr + 8);
			relrosz = elfle64(phdr + 32);
		}else if(type == 0x6474e551){ /* PT_GNU_STACK */
			stack++;
			if((flags & 1) || (flags & 6) != 6){
				fclose(f);
				return 0;
			}
		}
	}
	fclose(f);
	return phnum == 6 && dynamic == 1 && dynsz == 32 &&
		relro == 1 && relrooff == (uint64_t)(dynoff - 0) &&
		relrosz == 4096 && stack == 1;
}

/*
 * mov edi, imm32 ; mov eax, 60 (SYS_exit) ; syscall
 */
static unsigned char*
exitcode(int code, long *lenp)
{
	static unsigned char buf[12];

	buf[0] = 0xbf;			/* mov edi, imm32 */
	buf[1] = code;
	buf[2] = 0;
	buf[3] = 0;
	buf[4] = 0;
	buf[5] = 0xb8;			/* mov eax, imm32 */
	buf[6] = 60;			/* SYS_exit */
	buf[7] = 0;
	buf[8] = 0;
	buf[9] = 0;
	buf[10] = 0x0f;			/* syscall */
	buf[11] = 0x05;
	*lenp = sizeof buf;
	return buf;
}

static void
runandcheck(const char *path, int wantexit)
{
	pid_t pid;
	int status;

	pid = fork();
	if(pid == 0){
		execl(path, path, (char*)0);
		_exit(127);	/* execl failed - never a "the code ran" false pass */
	}
	waitpid(pid, &status, 0);
	expect(WIFEXITED(status), "child did not exit normally");
	if(WIFEXITED(status))
		expect(WEXITSTATUS(status) == wantexit, "child exit code matched");
}

int
main(void)
{
	const char *path = "/tmp/test_elf64_out";
	unsigned char *code;
	long len;

	code = exitcode(42, &len);
	expect(elf64write((char*)path, code, len, 0, 0, 0, Elf64MachineX86_64) == 0, "elf64write succeeded");
	expect(check_noexec_stack(path), "ELF has one RW non-executable PT_GNU_STACK");
	runandcheck(path, 42);
	unlink(path);

	/* Different exit code, different entry offset (padding before
	 * the real code) - confirms e_entry is computed, not hardcoded
	 * to "right after the headers" by accident. */
	{
		unsigned char padded[4+12];
		long codelen;
		unsigned char *inner;

		memset(padded, 0x90, 4);	/* NOPs - never executed */
		inner = exitcode(7, &codelen);
		memcpy(padded+4, inner, codelen);
		expect(elf64write((char*)path, padded, sizeof padded, 4, 0, 0, Elf64MachineX86_64) == 0,
			"elf64write with entry offset succeeded");
		runandcheck(path, 7);
		unlink(path);
	}

	/*
	 * A real second PT_LOAD: reads a 4-byte int straight out of the
	 * data segment via absolute [disp32] addressing (mod=00/rm=100
	 * SIB, base=101/index=100 - "no base register", the exact same
	 * encoding alef-cc/backend/amd64/asm6.c's own Dabs uses for a global variable's
	 * address) and exits with it - proves the kernel actually maps
	 * BOTH segments at the addresses this function claims (Elf64Base/
	 * Elf64DataBase in elf64.c), not just the code one, and that a
	 * cross-segment (code reading data) absolute reference resolves
	 * to the real value at runtime, independent of six.h/asm6.c ever
	 * being involved (same "hand-assembled, no dependency on the rest
	 * of the backend" spirit as exitcode() above).
	 */
	{
		unsigned char dcode[16];
		unsigned char ddata[4];

		dcode[0] = 0x8b; dcode[1] = 0x04; dcode[2] = 0x25;	/* mov eax, [0x600000] */
		dcode[3] = 0x00; dcode[4] = 0x00; dcode[5] = 0x60; dcode[6] = 0x00;
		dcode[7] = 0x89; dcode[8] = 0xc7;			/* mov edi, eax */
		dcode[9] = 0xb8; dcode[10] = 60; dcode[11] = 0; dcode[12] = 0; dcode[13] = 0; /* mov eax, 60 */
		dcode[14] = 0x0f; dcode[15] = 0x05;			/* syscall */

		ddata[0] = 99; ddata[1] = 0; ddata[2] = 0; ddata[3] = 0;	/* int32 99, little-endian */

		expect(elf64write((char*)path, dcode, sizeof dcode, 0, ddata, sizeof ddata, Elf64MachineX86_64) == 0,
			"elf64write with a real data segment succeeded");
		expect(check_noexec_stack(path), "data ELF has one RW non-executable PT_GNU_STACK");
		runandcheck(path, 99);
		unlink(path);
	}

	/* Exercise the dynamic writer's program-header accounting directly.
	 * The miniature .dynamic has DT_PLTGOT followed by DT_NULL; the data
	 * page is fully covered by RELRO and PT_DYNAMIC stops at that terminator. */
	{
		unsigned char ddata[4096];
		unsigned char *dcode;
		long codelen;

		memset(ddata, 0, sizeof ddata);
		elfput64(ddata, 3); /* DT_PLTGOT */
		elfput64(ddata + 8, Elf64DataBase);
		/* DT_NULL and its zero value already occupy bytes 16..31. */
		dcode = exitcode(42, &codelen);
		expect(elf64writedyn((char*)path, dcode, codelen, 0, NULL, 0, ddata,
			sizeof ddata, 0, "/lib64/ld-linux-x86-64.so.2",
			Elf64MachineX86_64) == 0, "elf64writedyn succeeded");
		expect(check_dynamic_headers(path),
			"dynamic ELF has exact PT_DYNAMIC, page RELRO, and non-executable stack");
		unlink(path);
	}

	printf("%d failures\n", failures);
	return failures != 0;
}
