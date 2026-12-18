/*
 * RelPCRel32/RelGotPCRel32/RelPlt32 through the real linker: a hand-
 * encoded amd64 object (obj6write()) linked by build/alef-ld into a
 * fixed-address executable and run - the program exits with the sum of
 * what it read through each relocation. Then the same from C source:
 * alefc -fPIE/-fPIC objects must carry their code model and no
 * absolute (RelAbs32) code reference at all, and still run; linked
 * -pie they form an ET_DYN the loader places at a different address
 * on every run.
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

#include "../../objfmt/obj6.h"

static int failures = 0;

static void
expect(int cond, const char *what)
{
	if(!cond){
		fprintf(stderr, "FAIL: %s\n", what);
		failures++;
	}
}

static const char *obj = "/tmp/test_pcrel.o";
static const char *prog = "/tmp/test_pcrel";

/* Links `obj` into `prog` (1: `-d`, against the system libc; 2: `-d
 * -pie`; 3: `-pie` alone, a static PIE); returns alef-ld's exit status. */
static int
linkobj(int mode)
{
	char cmd[512];
	const char *ld = getenv("ALEF_LD");
	int st;

	snprintf(cmd, sizeof cmd, "%s %s-o %s %s 2>/dev/null",
		ld && *ld ? ld : "build/alef-ld",
		mode == 3 ? "-pie " : mode == 2 ? "-d -pie " : mode == 1 ? "-d " : "", prog, obj);
	st = system(cmd);
	return st == -1 || !WIFEXITED(st) ? -1 : WEXITSTATUS(st);
}

static int
run(void)
{
	int st = system(prog);

	return st == -1 || !WIFEXITED(st) ? -1 : WEXITSTATUS(st);
}

/* The opcode byte of the GOTPCREL load in the linked `prog`: found by
 * the bytes following it (`mov (%rax),%rax; xor %ecx,%ecx`). */
static int
gotopcode(void)
{
	static unsigned char buf[1 << 20];
	static const unsigned char after[] = { 0x48, 0x8b, 0x00, 0x31, 0xc9 };
	FILE *f = fopen(prog, "rb");
	long n, i;

	if(f == NULL)
		return -1;
	n = (long)fread(buf, 1, sizeof buf, f);
	fclose(f);
	for(i = 7; i + (long)sizeof after <= n; i++)
		if(memcmp(buf + i, after, sizeof after) == 0)
			return buf[i - 6];
	return -1;
}

static const char *csrc = "/tmp/test_pcrel.c";

/*
 * Globals of every storage shape the backend addresses: scalars, a
 * static, double and long double (SSE/x87 loads), arrays, strings, a
 * data pointer and a function pointer in data, a function pointer in a
 * local, and an imported libc object (stdout).
 */
static const char *program =
	"#include <stdio.h>\n"
	"#include <string.h>\n"
	"int g = 40;\n"
	"static int s = 2;\n"
	"double d = 1.5;\n"
	"long double ld = 2.25L;\n"
	"char buf[16];\n"
	"int *pg = &g;\n"
	"static int add(int a, int b){ return a + b; }\n"
	"int (*fp)(int, int) = add;\n"
	"struct P { int x, y; } pts[3] = { {1,2}, {3,4}, {5,6} };\n"
	"int main(void){\n"
	"	int (*lp)(int,int) = add;\n"
	"	int *q = &g;\n"
	"	strcpy(buf, \"hello\");\n"
	"	d = d * 2 + ld;\n"
	"	pts[1].y += s;\n"
	"	fprintf(stdout, \"%s %d %d %d %g %d %d\\n\", buf, g + s, *pg,\n"
	"		fp(1,2) + lp(3,4), d, pts[1].y, *q);\n"
	"	return 0;\n"
	"}\n";

/* alefc `flag` -c csrc -o obj; returns its exit status. */
static int
compile(const char *flag)
{
	char cmd[512];
	const char *cc = getenv("ALEFC");
	int st;

	snprintf(cmd, sizeof cmd, "%s %s -c -o %s %s",
		cc && *cc ? cc : "build/alefc-bootstrap", flag, obj, csrc);
	st = system(cmd);
	return st == -1 || !WIFEXITED(st) ? -1 : WEXITSTATUS(st);
}

/* The object's code model, or -1; *nabs32 = its RelAbs32 count. */
static int
objmodel(int *nabs32)
{
	unsigned char *code, *data, *rodata, *init, *fini;
	long codelen, datalen, bsslen, rodatalen, initlen, finilen;
	Obj6Sym *syms;
	Obj6Reloc *relocs;
	char *filename;
	Obj6Line *lines;
	int nsyms, nrelocs, nlines, i;

	if(obj6read((char*)obj, &code, &codelen, &data, &datalen, &bsslen,
	    &rodata, &rodatalen, &init, &initlen, &fini, &finilen,
	    &syms, &nsyms, &relocs, &nrelocs, &filename, &lines, &nlines) != 0)
		return -1;
	*nabs32 = 0;
	for(i = 0; i < nrelocs; i++)
		if(relocs[i].type == RelAbs32)
			(*nabs32)++;
	return obj6picmode;
}

/* e_type of `prog`, or -1. */
static int
elftype(void)
{
	unsigned char h[18];
	FILE *f = fopen(prog, "rb");
	int ok;

	if(f == NULL)
		return -1;
	ok = fread(h, 1, sizeof h, f) == sizeof h;
	fclose(f);
	return ok ? h[16] | h[17] << 8 : -1;
}

/* Whether `prog`'s first program header is PT_PHDR. */
static int
hasphdr(void)
{
	unsigned char h[64 + 56];
	FILE *f = fopen(prog, "rb");
	int ok;

	if(f == NULL)
		return 0;
	ok = fread(h, 1, sizeof h, f) == sizeof h;
	fclose(f);
	return ok && h[64] == 6 && h[65] == 0 && h[66] == 0 && h[67] == 0;
}

/* Whether `prog` has a PT_INTERP program header. */
static int
hasinterp(void)
{
	unsigned char h[64 + 56*16];
	FILE *f = fopen(prog, "rb");
	size_t n;
	int i, ph;

	if(f == NULL)
		return 0;
	n = fread(h, 1, sizeof h, f);
	fclose(f);
	if(n < 64)
		return 0;
	ph = h[56] | h[57] << 8;
	for(i = 0; i < ph && 64 + 56*(i+1) <= (int)n; i++)
		if(h[64 + 56*i] == 3)
			return 1;
	return 0;
}

/* Whether `prog` has a program header of type `type`. */
static int
hasphdrtype(int type)
{
	unsigned char h[64 + 56*16];
	FILE *f = fopen(prog, "rb");
	size_t n;
	int i, ph;

	if(f == NULL)
		return 0;
	n = fread(h, 1, sizeof h, f);
	fclose(f);
	if(n < 64)
		return 0;
	ph = h[56] | h[57] << 8;
	for(i = 0; i < ph && 64 + 56*(i+1) <= (int)n; i++)
		if(h[64 + 56*i] == type && h[65 + 56*i] == 0)
			return 1;
	return 0;
}

/* Runs `prog`, its stdout into out[]. */
static int
runout(char *out, size_t n)
{
	FILE *p = popen(prog, "r");
	size_t k;

	if(p == NULL)
		return 0;
	k = fread(out, 1, n - 1, p);
	out[k] = 0;
	return pclose(p) == 0;
}

/* Runs `prog`, whose stdout must be exactly `want`. */
static int
runsays(const char *want)
{
	char cmd[512], got[256];
	FILE *p;
	size_t n;

	snprintf(cmd, sizeof cmd, "%s", prog);
	p = popen(cmd, "r");
	if(p == NULL)
		return 0;
	n = fread(got, 1, sizeof got - 1, p);
	got[n] = 0;
	return pclose(p) == 0 && strcmp(got, want) == 0;
}

/* Links `obj` into `prog` the way a user would, through alefc, with
 * the link flag `flag` ("" or "-pie"). */
static int
cclink(const char *flag)
{
	char cmd[512];
	const char *cc = getenv("ALEFC");
	int st;

	snprintf(cmd, sizeof cmd, "%s %s -o %s %s 2>/dev/null",
		cc && *cc ? cc : "build/alefc-bootstrap", flag, prog, obj);
	st = system(cmd);
	return st == -1 || !WIFEXITED(st) ? -1 : WEXITSTATUS(st);
}

static void
sym(Obj6Sym *s, char *name, int section, long offset)
{
	strcpy(s->name, name);
	s->section = section;
	s->global = 1;
	s->offset = offset;
}

static void
rel(Obj6Reloc *r, char *name, int type, long offset, long addend)
{
	strcpy(r->name, name);
	r->section = Obj6Code;
	r->type = type;
	r->offset = offset;
	r->addend = addend;
}

int
main(void)
{
	/*
	 * main:
	 *   mov  g@GOTPCREL(%rip), %rax   48 8b 05 <d32>        g = 10
	 *   mov  (%rax), %eax             8b 00
	 *   add  h(%rip), %eax            03 05 <d32>           h = 20
	 *   movl $5, k(%rip)              c7 05 <d32> <imm32>   (addend -8)
	 *   add  k(%rip), %eax            03 05 <d32>
	 *   push %rax                     50
	 *   call f@PLT                    e8 <d32>              f() = 7
	 *   pop  %rcx                     59
	 *   add  %ecx, %eax               01 c8
	 *   exit(%eax)                    89 c7 b8 3c 00 00 00 0f 05
	 * f:
	 *   mov  $7, %eax ; ret           b8 07 00 00 00 c3
	 */
	unsigned char code[] = {
		0x48, 0x8b, 0x05, 0, 0, 0, 0,
		0x8b, 0x00,
		0x03, 0x05, 0, 0, 0, 0,
		0xc7, 0x05, 0, 0, 0, 0, 5, 0, 0, 0,
		0x03, 0x05, 0, 0, 0, 0,
		0x50,
		0xe8, 0, 0, 0, 0,
		0x59,
		0x01, 0xc8,
		0x89, 0xc7, 0xb8, 60, 0, 0, 0, 0x0f, 0x05,
		0xb8, 7, 0, 0, 0, 0xc3,
	};
	unsigned char data[12] = { 10, 0, 0, 0, 20, 0, 0, 0, 0, 0, 0, 0 };
	Obj6Sym syms[5];
	Obj6Reloc relocs[5];

#if !defined(__x86_64__)
	printf("skipped: not an amd64 host\n");
	return 0;
#endif
	memset(syms, 0, sizeof syms);
	memset(relocs, 0, sizeof relocs);
	sym(&syms[0], "main", Obj6Code, 0);
	sym(&syms[1], "f", Obj6Code, sizeof code - 6);
	sym(&syms[2], "g", Obj6Data, 0);
	sym(&syms[3], "h", Obj6Data, 4);
	sym(&syms[4], "k", Obj6Data, 8);
	rel(&relocs[0], "g", RelGotPCRel32, 3, -4);
	rel(&relocs[1], "h", RelPCRel32, 11, -4);
	rel(&relocs[2], "k", RelPCRel32, 17, -8);
	rel(&relocs[3], "k", RelPCRel32, 27, -4);
	rel(&relocs[4], "f", RelPlt32, 33, -4);

	obj6picmode = Obj6Pie;
	expect(obj6write((char*)obj, code, sizeof code, data, sizeof data, 0,
		0, 0, 0, 0, 0, 0, syms, 5, relocs, 5, 0, 0, 0) == 0, "obj6write");
	expect(linkobj(0) == 0, "alef-ld links PC32/GOTPCREL/PLT32 relocations");
	expect(run() == 42, "PC-relative loads, GOTPCREL relaxed to lea, PLT32 call");

	/* No absolute address anywhere: a static PIE needs no start code. */
	expect(linkobj(3) == 0 && elftype() == 3 && run() == 42, "static PIE of the same object");

	/* A GOTPCREL on anything but `mov` cannot be relaxed to `lea`. */
	code[1] = 0x03;		/* add g@GOTPCREL(%rip), %rax */
	expect(obj6write((char*)obj, code, sizeof code, data, sizeof data, 0,
		0, 0, 0, 0, 0, 0, syms, 5, relocs, 5, 0, 0, 0) == 0, "obj6write (non-mov GOTPCREL)");
	expect(linkobj(0) != 0, "non-mov GOTPCREL without a GOT is refused");

	/*
	 * Dynamic link: an imported data object already owns a GOT slot, so
	 * its GOTPCREL load stays a `mov` through it; PLT32 reaches libc.
	 *   mov  environ@GOTPCREL(%rip), %rax   48 8b 05 <d32>
	 *   mov  (%rax), %rax                   48 8b 00
	 *   xor  %ecx, %ecx ; test %rax, %rax ; setne %cl
	 *   push %rcx
	 *   mov  $-5, %edi ; call abs@PLT
	 *   pop  %rcx ; add %ecx, %eax ; ret    -> 6
	 */
	{
		unsigned char dcode[] = {
			0x48, 0x8b, 0x05, 0, 0, 0, 0,
			0x48, 0x8b, 0x00,
			0x31, 0xc9, 0x48, 0x85, 0xc0, 0x0f, 0x95, 0xc1,
			0x51,
			0xbf, 0xfb, 0xff, 0xff, 0xff,
			0xe8, 0, 0, 0, 0,
			0x59, 0x01, 0xc8, 0xc3,
		};

		rel(&relocs[0], "environ", RelGotPCRel32, 3, -4);
		rel(&relocs[1], "abs", RelPlt32, 25, -4);
		expect(obj6write((char*)obj, dcode, sizeof dcode, 0, 0, 0,
			0, 0, 0, 0, 0, 0, syms, 1, relocs, 2, 0, 0, 0) == 0, "obj6write (dynamic)");
		expect(linkobj(1) == 0, "alef-ld -d links GOTPCREL/PLT32 imports");
		expect(gotopcode() == 0x8b, "imported data keeps its GOT load (not relaxed)");
		expect(run() == 6, "GOTPCREL through an import's GOT slot, PLT32 into libc");
		expect(linkobj(2) == 0 && run() == 6, "same object linked -pie");

		/* a pointer baked into code cannot be fixed up in a PIE */
		rel(&relocs[2], "abs", RelAbs64, 10, 0);
		expect(obj6write((char*)obj, dcode, sizeof dcode, 0, 0, 0,
			0, 0, 0, 0, 0, 0, syms, 1, relocs, 3, 0, 0, 0) == 0, "obj6write (RelAbs64 in code)");
		expect(linkobj(2) != 0, "-pie refuses an absolute address in code");
	}

	/* A pointer in data, static PIE, and no start code to apply the
	 * relocation: refused rather than left pointing at the link address. */
	{
		unsigned char ret[] = { 0x31, 0xff, 0xb8, 60, 0, 0, 0, 0x0f, 0x05 };
		unsigned char pdata[8] = { 0 };

		rel(&relocs[0], "main", RelAbs64, 0, 0);
		relocs[0].section = Obj6Data;
		expect(obj6write((char*)obj, ret, sizeof ret, pdata, sizeof pdata, 0,
			0, 0, 0, 0, 0, 0, syms, 1, relocs, 1, 0, 0, 0) == 0, "obj6write (pointer in data)");
		expect(linkobj(3) != 0, "static PIE without self-relocating start code refused");
		expect(linkobj(0) == 0 && run() == 0, "same object links fixed-address");
	}

	/* From C source. */
	{
		static const char *want = "hello 42 40 10 5.25 6 40\n";
		FILE *f = fopen(csrc, "w");
		int nabs;

		expect(f != NULL && fputs(program, f) >= 0 && fclose(f) == 0, "write C source");
		expect(compile("-fno-pie") == 0 && objmodel(&nabs) == Obj6Nopic,
			"-fno-pie: Obj6Nopic object");
		expect(compile("") == 0 && objmodel(&nabs) == Obj6Pie,
			"no flag: Obj6Pie object (PIE by default)");
		expect(compile("-fPIE") == 0, "alefc -fPIE compiles");
		expect(objmodel(&nabs) == Obj6Pie, "-fPIE object marked Obj6Pie");
		expect(nabs == 0, "-fPIE object has no RelAbs32");
		expect(cclink("") == 0 && runsays(want), "-fPIE program runs");
		expect(compile("-fPIC") == 0, "alefc -fPIC compiles");
		expect(objmodel(&nabs) == Obj6Pic, "-fPIC object marked Obj6Pic");
		expect(nabs == 0, "-fPIC object has no RelAbs32");
		expect(cclink("") == 0 && runsays(want), "-fPIC program runs");
		expect(cclink("-pie") == 0 && runsays(want), "-fPIC object linked -pie runs");
		unlink(csrc);
	}

	/* -pie: an ET_DYN with PT_PHDR, placed anew by every exec; the
	 * pointers initialized in data (R_X86_64_RELATIVE) follow it. */
	{
		static const char *aslr =
			"#include <stdio.h>\n"
			"int g = 7;\n"
			"int *pg = &g;\n"
			"static int f(void){ return 1; }\n"
			"int (*pf)(void) = f;\n"
			"int main(void){ printf(\"%p %d %d\\n\", (void*)&g, *pg, pf()); return 0; }\n";
		char out1[256], out2[256];
		int noaslr = getenv("ALEF_TEST_NO_ASLR") != NULL;
		FILE *f = fopen(csrc, "w");
		int nabs;

		expect(f != NULL && fputs(aslr, f) >= 0 && fclose(f) == 0, "write ASLR source");
		expect(compile("-fPIE") == 0 && objmodel(&nabs) == Obj6Pie, "ASLR source compiles -fPIE");
		expect(cclink("-pie") == 0, "alefc -pie links");
		expect(elftype() == 3, "-pie output is ET_DYN");
		expect(hasphdr(), "-pie output has PT_PHDR");
		expect(runout(out1, sizeof out1) && runout(out2, sizeof out2),
			"-pie program runs twice");
		expect(strstr(out1, " 7 1\n") != NULL && strstr(out2, " 7 1\n") != NULL,
			"relocated data pointers are right");
		/* valgrind loads every program at the same address: there the
		 * Makefile's valgrind target sets ALEF_TEST_NO_ASLR. */
		expect(noaslr || strcmp(out1, out2) != 0, "load address differs between runs (ASLR)");
		expect(cclink("-no-pie") == 0 && elftype() == 2, "same object linked -no-pie is ET_EXEC");
		expect(cclink("") == 0 && elftype() == 3, "no link flag: PIE by default");
		expect(cclink("-static-pie") == 0 && elftype() == 3 && !hasinterp(),
			"-static-pie: ET_DYN without PT_INTERP");
		expect(hasphdrtype(2), "-static-pie: PT_DYNAMIC (DF_1_PIE) present");
		expect(runout(out1, sizeof out1) && runout(out2, sizeof out2) &&
			strstr(out1, " 7 1\n") != NULL && strstr(out2, " 7 1\n") != NULL,
			"-static-pie runs, data pointers relocated by its own start code");
		expect(noaslr || strcmp(out1, out2) != 0, "-static-pie load address differs between runs");
		expect(compile("-fno-pie") == 0 && cclink("-pie") != 0, "-pie refuses an object without -fPIE");
		unlink(csrc);
	}

	/*
	 * Code sizes byte by byte across a page boundary: a dynamic link
	 * appends a _start stub, and with segments on consecutive pages (a
	 * PIE) its bytes must be in the layout from the start, or .data -
	 * where the dynamic structures live - moves under the writer. The
	 * object: main returning 0, padded with nops to the size wanted.
	 */
	{
		static unsigned char pad[4200];
		Obj6Sym msym;
		long size;
		int bad = 0;

		memset(&msym, 0, sizeof msym);
		strcpy(msym.name, "main");
		msym.section = Obj6Code;
		msym.global = 1;
		for(size = 3600; size < 4100 && !bad; size += 2){
			memset(pad, 0x90, sizeof pad);	/* nop */
			pad[0] = 0x31; pad[1] = 0xc0;		/* xor %eax, %eax */
			pad[2] = 0xc3;				/* ret */
			obj6picmode = Obj6Pie;
			bad = obj6write((char*)obj, pad, size, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				&msym, 1, 0, 0, 0, 0, 0) != 0 || linkobj(2) != 0 || run() != 0;
			obj6picmode = Obj6Nopic;
		}
		expect(!bad, "dynamic PIE links and runs at every code size across a page");
	}

	/* Each object's data keeps its alignment whatever the size of the
	 * one linked before it (an odd `char a[] = "ab"`): a misaligned
	 * pthread mutex makes the kernel's futex refuse it. */
	{
		char cmd[1024];
		const char *cc = getenv("ALEFC");
		FILE *f;
		int ok = 1;

		f = fopen("/tmp/test_pcrel_odd.c", "w");
		ok = ok && f && fputs("char odd[3] = \"ab\";\n", f) >= 0 && fclose(f) == 0;
		f = fopen("/tmp/test_pcrel_al.c", "w");
		ok = ok && f && fputs("#include <pthread.h>\n#include <stdint.h>\n"
			"extern char odd[];\nlong v = 5;\ndouble d = 1.5;\n"
			"static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;\n"
			"int main(void){ pthread_mutex_lock(&m); pthread_mutex_unlock(&m);\n"
			"	return (uintptr_t)&v % 8 == 0 && (uintptr_t)&d % 8 == 0 &&\n"
			"		(uintptr_t)&m % 8 == 0 && odd[1] == 'b' ? 0 : 1; }\n", f) >= 0 && fclose(f) == 0;
		snprintf(cmd, sizeof cmd, "%s -pthread -o %s /tmp/test_pcrel_odd.c /tmp/test_pcrel_al.c && %s",
			cc && *cc ? cc : "build/alefc-bootstrap", prog, prog);
		expect(ok && system(cmd) == 0, "objects after an odd-sized one keep their data aligned");
		unlink("/tmp/test_pcrel_odd.c");
		unlink("/tmp/test_pcrel_al.c");
	}

	/* RISC-V: auipc-relative code and a static PIE that relocates itself
	 * from main (under qemu-riscv64, when there is one) */
	if(system("command -v qemu-riscv64 >/dev/null 2>&1") == 0){
		static const char *rv =
			"extern void exit(int);\n"
			"int g = 40;\nint *pg = &g;\nint tab[3] = { 1, 2, 3 };\nint *pt = &tab[2];\n"
			"int\nadd(int a, int b)\n{\n\treturn a + b;\n}\n"
			"int (*fp)(int, int) = add;\n"
			"void\nmain(void)\n{\n\texit(*pg + *pt + fp(1, 2) + g);\n}\n";
		char cmd[1024];
		const char *cc = getenv("ALEFC");
		FILE *f = fopen("/tmp/test_pcrel_rv.l", "w");
		int st;

		expect(f != NULL && fputs(rv, f) >= 0 && fclose(f) == 0, "write RISC-V source");
		snprintf(cmd, sizeof cmd, "%s -6 -march=riscv64 -fPIE -static-pie -o %s "
			"runtime/bare/riscv64/rtsoft.l /tmp/test_pcrel_rv.l",
			cc && *cc ? cc : "build/alefc-bootstrap", prog);
		expect(system(cmd) == 0, "RISC-V -fPIE -static-pie links");
		expect(elftype() == 3, "RISC-V static PIE is ET_DYN");
		snprintf(cmd, sizeof cmd, "qemu-riscv64 %s", prog);
		st = system(cmd);
		expect(st != -1 && WIFEXITED(st) && WEXITSTATUS(st) == 86,
			"RISC-V static PIE runs, data pointers relocated");
		unlink("/tmp/test_pcrel_rv.l");
	}

	unlink(obj);
	unlink(prog);
	if(failures == 0)
		printf("0 failures\n");
	return failures != 0;
}
