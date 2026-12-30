/*
 * Validates alef-cc/backend/amd64/asm6.c (six_encode()) in isolation, same spirit as
 * test_elf64.c: build a small Inst chain by hand (no instruction
 * selection exists yet - see the plan's the native backend), encode it, and
 * confirm the resulting bytes are both byte-for-byte what a human
 * assembling the same amd64 instructions by hand would produce AND
 * (via elf64write(), already verified on its own) an amd64 Linux
 * kernel will actually run correctly.
 */
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../alef-cc/backend/amd64/six.h"
#include "../../objfmt/elf64.h"

static int failures = 0;

static void
expect(int cond, const char *what)
{
	if(!cond){
		fprintf(stderr, "FAIL: %s\n", what);
		failures++;
	}
}

static void
runandcheck(const char *path, int wantexit)
{
	pid_t pid;
	int status;

	pid = fork();
	if(pid == 0){
		execl(path, path, (char*)0);
		_exit(127);
	}
	waitpid(pid, &status, 0);
	expect(WIFEXITED(status), "child did not exit normally");
	if(WIFEXITED(status))
		expect(WEXITSTATUS(status) == wantexit, "child exit code matched");
}

/* Same exit(42) sequence test_elf64.c hand-assembled - proves
 * six_encode() produces IDENTICAL bytes to a human doing it by hand. */
static void
test_matches_handwritten(void)
{
	Inst movedi, moveax, sys;
	unsigned char want[12] = {
		0xbf, 42, 0, 0, 0,
		0xb8, 60, 0, 0, 0,
		0x0f, 0x05,
	};
	unsigned char got[32];
	long n;

	memset(&movedi, 0, sizeof movedi);
	movedi.op = AMOV;
	movedi.width = 4;
	movedi.dst.type = Dreg; movedi.dst.reg = Rdi;
	movedi.src.type = Dconst; movedi.src.ival = 42;
	movedi.next = &moveax;

	memset(&moveax, 0, sizeof moveax);
	moveax.op = AMOV;
	moveax.width = 4;
	moveax.dst.type = Dreg; moveax.dst.reg = Rax;
	moveax.src.type = Dconst; moveax.src.ival = 60;
	moveax.next = &sys;

	memset(&sys, 0, sizeof sys);
	sys.op = ASYSCALL;
	sys.next = 0;

	n = six_encode(&movedi, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == sizeof want, "encoded length matched");
	expect(n == sizeof want && memcmp(got, want, n) == 0, "encoded bytes matched hand-written reference");
}

/* ASUBI must omit a bare REX on low 32-bit registers, but retain REX.W
 * for 64-bit operands and REX.B when extending the destination to R8+. */
static void
test_asubi_rex(void)
{
	Inst in;
	unsigned char got[16];
	unsigned char low32[] = { 0x81, 0xe8, 1, 0, 0, 0 };
	unsigned char low64[] = { 0x48, 0x81, 0xe8, 1, 0, 0, 0 };
	unsigned char high32[] = { 0x41, 0x81, 0xe8, 1, 0, 0, 0 };
	long n;

	memset(&in, 0, sizeof in);
	in.op = ASUBI;
	in.dst.type = Dreg;
	in.dst.reg = Rax;
	in.src.type = Dconst;
	in.src.ival = 1;
	in.width = 4;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == sizeof low32 && memcmp(got, low32, sizeof low32) == 0,
		"ASUBI omits redundant bare REX on low 32-bit register");

	in.width = 8;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == sizeof low64 && memcmp(got, low64, sizeof low64) == 0,
		"ASUBI retains REX.W on 64-bit register");

	in.width = 4;
	in.dst.reg = R8;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == sizeof high32 && memcmp(got, high32, sizeof high32) == 0,
		"ASUBI retains REX.B on extended register");
}

/* Byte registers AL..BL need no REX, while SPL..DIL require neutral 0x40
 * and R8B+ require extension. instlen() must make the same choice as encoder. */
static void
test_byte_rex(void)
{
	Inst in;
	unsigned char got[16];
	long n;

	memset(&in, 0, sizeof in);
	in.op = AMOV; in.width = 1;
	in.dst.type = Dreg; in.src.type = Dreg;
	in.dst.reg = Rax; in.src.reg = Rbx;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 2 && got[0] == 0x88 && got[1] == 0xd8,
		"byte mov AL/BL omits neutral REX");
	in.dst.reg = Rdi; in.src.reg = Rax;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x40 && got[1] == 0x88,
		"byte mov involving DIL retains neutral REX");
	in.dst.reg = R8; in.src.reg = Rax;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x41 && got[1] == 0x88,
		"byte mov involving R8B retains extension REX");

	in.src.type = Dconst; in.src.ival = 7;
	in.dst.reg = Rax;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 2 && got[0] == 0xb0 && got[1] == 7,
		"byte immediate to AL omits neutral REX");
	in.dst.reg = Rdi;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x40 && got[1] == 0xb7,
		"byte immediate to DIL includes neutral REX");
	in.dst.reg = R15;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x41 && got[1] == 0xb7,
		"byte immediate to R15B includes extension REX");

	in.op = AMOVZXB; in.width = 4; in.dst.reg = Rax; in.src.type = Dreg;
	in.src.reg = Rdi;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 4 && got[0] == 0x40 && got[1] == 0x0f && got[2] == 0xb6,
		"MOVZX byte source DIL includes neutral REX");
}

/* Check operand-size/extension interactions across 16/32/64-bit MOVs,
 * including both R8 and R15, while keeping the low-register encodings lean. */
static void
test_rex_width_matrix(void)
{
	Inst in;
	unsigned char got[16];
	long n;

	memset(&in, 0, sizeof in);
	in.op = AMOV; in.dst.type = Dreg; in.src.type = Dreg;
	in.dst.reg = Rax; in.src.reg = Rbx;
	in.width = 2;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x66 && got[1] == 0x89,
		"16-bit low-register MOV uses operand-size prefix without REX");
	in.width = 4;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 2 && got[0] == 0x89,
		"32-bit low-register MOV omits REX");
	in.width = 8;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x48 && got[1] == 0x89,
		"64-bit low-register MOV keeps REX.W");

	in.dst.reg = R8; in.src.reg = Rax; in.width = 2;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 4 && got[0] == 0x66 && got[1] == 0x41,
		"16-bit MOV to R8 uses REX.B");
	in.dst.reg = R15; in.src.reg = Rax; in.width = 4;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x41,
		"32-bit MOV to R15 uses REX.B");
	in.dst.reg = Rax; in.src.reg = R15; in.width = 8;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 3 && got[0] == 0x4c,
		"64-bit MOV from R15 uses REX.R and REX.W");
}

/* Byte-for-byte golden sequence mirrored by tests/asm/rex-byte.s. This
 * provides a direct cross-path reference for six_encode() vs alef-as. */
static void
test_rex_byte_parity_golden(void)
{
	Inst in[6];
	unsigned char got[32];
	unsigned char want[] = {
		0xb0, 0x2a,             /* mov $42,%al: no REX */
		0x88, 0xc3,             /* mov %al,%bl: no REX */
		0x38, 0xc3,             /* cmp %al,%bl: no REX */
		0x40, 0x88, 0xdf,       /* mov %bl,%dil: neutral REX */
		0x41, 0x88, 0xf8,       /* mov %dil,%r8b: REX.B */
		0x45, 0x0f, 0xb6, 0xc0, /* movzx %r8b,%r8d: REX.R+B */
	};
	long n;
	int i;

	memset(in, 0, sizeof in);
	for(i = 0; i < 6; i++)
		in[i].next = i == 5 ? 0 : &in[i+1];
	in[0].op = AMOV; in[0].width = 1;
	in[0].dst.type = Dreg; in[0].dst.reg = Rax;
	in[0].src.type = Dconst; in[0].src.ival = 42;
	in[1].op = AMOV; in[1].width = 1;
	in[1].dst.type = Dreg; in[1].dst.reg = Rbx;
	in[1].src.type = Dreg; in[1].src.reg = Rax;
	in[2].op = ACMP; in[2].width = 1;
	in[2].dst.type = Dreg; in[2].dst.reg = Rbx;
	in[2].src.type = Dreg; in[2].src.reg = Rax;
	in[3].op = AMOV; in[3].width = 1;
	in[3].dst.type = Dreg; in[3].dst.reg = Rdi;
	in[3].src.type = Dreg; in[3].src.reg = Rbx;
	in[4].op = AMOV; in[4].width = 1;
	in[4].dst.type = Dreg; in[4].dst.reg = R8;
	in[4].src.type = Dreg; in[4].src.reg = Rdi;
	in[5].op = AMOVZXB; in[5].width = 4;
	in[5].dst.type = Dreg; in[5].dst.reg = R8;
	in[5].src.type = Dreg; in[5].src.reg = R8;

	n = six_encode(in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == sizeof want && memcmp(got, want, sizeof want) == 0,
		"six_encode byte-REX sequence matches alef-as golden fixture");
}

/* Self-moves are removable only when their operand width has no hidden
 * architectural side effect; a 32-bit write clears the upper half. */
static void
test_self_move(void)
{
	Inst in;
	unsigned char got[16];
	long n;

	memset(&in, 0, sizeof in);
	in.op = AMOV; in.dst.type = Dreg; in.src.type = Dreg;
	in.dst.reg = Rax; in.src.reg = Rax;
	in.width = 1;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 0, "byte self-move emits no instruction");
	in.width = 2;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 0, "word self-move emits no instruction");
	in.width = 8;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 0, "qword self-move emits no instruction");
	in.width = 4;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 2 && got[0] == 0x89 && got[1] == 0xc0,
		"dword self-move remains to preserve zero-extension semantics");

	in.dst.reg = R15; in.src.reg = R15; in.width = 8;
	n = six_encode(&in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 0, "extended-register qword self-move emits no instruction");
}

/* mov edi,5 ; mov ecx,37 ; add edi,ecx ; mov eax,60 ; syscall - exercises
 * AMOV-reg-reg (implicitly via ecx load), AADD, and running the result
 * through elf64write() end to end. Expected exit code: 5+37=42. */
static void
test_add_runs(void)
{
	Inst i1, i2, i3, i4, i5;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_add";

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 4;
	i1.dst.type = Dreg; i1.dst.reg = Rdi;
	i1.src.type = Dconst; i1.src.ival = 5;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 4;
	i2.dst.type = Dreg; i2.dst.reg = Rcx;
	i2.src.type = Dconst; i2.src.ival = 37;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = AADD; i3.width = 4;
	i3.dst.type = Dreg; i3.dst.reg = Rdi;
	i3.src.type = Dreg; i3.src.reg = Rcx;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AMOV; i4.width = 4;
	i4.dst.type = Dreg; i4.dst.reg = Rax;
	i4.src.type = Dconst; i4.src.ival = 60;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = ASYSCALL;
	i5.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "add-chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0, "elf64write with add-chain succeeded");
	runandcheck(path, 42);
	unlink(path);
}

/* Same, but using a 64-bit-wide register that needs the REX prefix
 * (R8) to make sure the R8-R15 REX.B/REX.R extension bits actually
 * get set, not just the low-8-register fast path. */
static void
test_extended_reg(void)
{
	Inst i1, i2, i3, i4;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_r8";

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 8;
	i1.dst.type = Dreg; i1.dst.reg = R8;
	i1.src.type = Dconst; i1.src.ival = 42;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 4;
	i2.dst.type = Dreg; i2.dst.reg = Rdi;
	i2.src.type = Dreg; i2.src.reg = R8;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = AMOV; i3.width = 4;
	i3.dst.type = Dreg; i3.dst.reg = Rax;
	i3.src.type = Dconst; i3.src.ival = 60;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = ASYSCALL;
	i4.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "r8-chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0, "elf64write with r8-chain succeeded");
	runandcheck(path, 42);
	unlink(path);
}

/*
 * Exercises the the native backend additions: APUSH/ASUBI/APOP (a real function
 * prologue - push rbp; mov rbp,rsp; sub rsp,16), AMOV to/from Dmem (a
 * local variable's [rbp+disp] stack slot), and AIMUL - the exact
 * building blocks alef-cc/backend/amd64/select.c's instruction selection now uses for
 * real Alef local variables/arithmetic (see its own header). Computes
 * (2+3)*4 through two stack slots, unlike test_add_runs()'s pure-
 * register arithmetic above.
 */
enum { Nlocalsinst = 12 };

static void
test_locals_and_mul(void)
{
	Inst insts[Nlocalsinst];
	int i;
	unsigned char code[128];
	long n;
	const char *path = "/tmp/test_six_locals";

	for(i = 0; i < Nlocalsinst; i++){
		memset(&insts[i], 0, sizeof insts[i]);
		if(i+1 < Nlocalsinst)
			insts[i].next = &insts[i+1];
	}

	/* prologue */
	i = 0;
	insts[i].op = APUSH; insts[i].dst.type = Dreg; insts[i].dst.reg = Rbp;
	i++;
	insts[i].op = AMOV; insts[i].width = 8;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rbp;
	insts[i].src.type = Dreg; insts[i].src.reg = Rsp;
	i++;
	insts[i].op = ASUBI; insts[i].width = 8;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rsp;
	insts[i].src.type = Dconst; insts[i].src.ival = 16;
	i++;

	/* x (at rbp-4) = 2 ; y (at rbp-8) = 3 */
	insts[i].op = AMOV; insts[i].width = 4;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rax;
	insts[i].src.type = Dconst; insts[i].src.ival = 2;
	i++;
	insts[i].op = AMOV; insts[i].width = 4;
	insts[i].dst.type = Dmem; insts[i].dst.reg = Rbp; insts[i].dst.ival = -4;
	insts[i].src.type = Dreg; insts[i].src.reg = Rax;
	i++;
	insts[i].op = AMOV; insts[i].width = 4;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rax;
	insts[i].src.type = Dconst; insts[i].src.ival = 3;
	i++;
	insts[i].op = AMOV; insts[i].width = 4;
	insts[i].dst.type = Dmem; insts[i].dst.reg = Rbp; insts[i].dst.ival = -8;
	insts[i].src.type = Dreg; insts[i].src.reg = Rax;
	i++;

	/* rax = x + y ; rax *= 4 */
	insts[i].op = AMOV; insts[i].width = 4;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rax;
	insts[i].src.type = Dmem; insts[i].src.reg = Rbp; insts[i].src.ival = -4;
	i++;
	insts[i].op = AMOV; insts[i].width = 4;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rcx;
	insts[i].src.type = Dmem; insts[i].src.reg = Rbp; insts[i].src.ival = -8;
	i++;
	insts[i].op = AADD; insts[i].width = 4;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rax;
	insts[i].src.type = Dreg; insts[i].src.reg = Rcx;
	i++;
	insts[i].op = AMOV; insts[i].width = 4;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rcx;
	insts[i].src.type = Dconst; insts[i].src.ival = 4;
	i++;
	insts[i].op = AIMUL; insts[i].width = 4;
	insts[i].dst.type = Dreg; insts[i].dst.reg = Rax;
	insts[i].src.type = Dreg; insts[i].src.reg = Rcx;

	/* epilogue + exit(rax): mov edi,eax ; mov eax,60 ; syscall */
	{
		Inst tail[4];
		int j;

		for(j = 0; j < 4; j++){
			memset(&tail[j], 0, sizeof tail[j]);
			tail[j].next = j+1<4 ? &tail[j+1] : 0;
		}
		tail[0].op = AMOV; tail[0].width = 4;
		tail[0].dst.type = Dreg; tail[0].dst.reg = Rdi;
		tail[0].src.type = Dreg; tail[0].src.reg = Rax;
		tail[1].op = AMOV; tail[1].width = 8;
		tail[1].dst.type = Dreg; tail[1].dst.reg = Rsp;
		tail[1].src.type = Dreg; tail[1].src.reg = Rbp;
		tail[2].op = APOP; tail[2].dst.type = Dreg; tail[2].dst.reg = Rbp;
		tail[3].op = AMOV; tail[3].width = 4;
		tail[3].dst.type = Dreg; tail[3].dst.reg = Rax;
		tail[3].src.type = Dconst; tail[3].src.ival = 60;

		Inst sys;
		memset(&sys, 0, sizeof sys);
		sys.op = ASYSCALL;
		tail[3].next = &sys;

		insts[Nlocalsinst-1].next = &tail[0];

		n = six_encode(insts, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
		expect(n > 0, "locals/imul chain encoded");
		expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0, "elf64write with locals/imul chain succeeded");
		runandcheck(path, 20);	/* (2+3)*4 */
		unlink(path);
	}
}

/* Small builder to keep the control-flow tests below (which need
 * more instructions, wired to labels rather than just each other)
 * from repeating test_locals_and_mul()'s own error-prone manual
 * index bookkeeping. */
enum { MaxBuild = 64 };
typedef struct { Inst insts[MaxBuild]; int n; } Ib;

static void
ibinit(Ib *b)
{
	b->n = 0;
}

static Inst*
ibadd(Ib *b, int op, int width)
{
	Inst *in;

	in = &b->insts[b->n++];
	memset(in, 0, sizeof *in);
	in->op = op;
	in->width = width;
	if(b->n > 1)
		b->insts[b->n-2].next = in;
	return in;
}

static void
ibreg(Ib *b, int op, int width, int dstreg, int srcreg)
{
	Inst *in;

	in = ibadd(b, op, width);
	in->dst.type = Dreg; in->dst.reg = dstreg;
	in->src.type = Dreg; in->src.reg = srcreg;
}

static void
ibconst(Ib *b, int op, int width, int dstreg, long ival)
{
	Inst *in;

	in = ibadd(b, op, width);
	in->dst.type = Dreg; in->dst.reg = dstreg;
	in->src.type = Dconst; in->src.ival = ival;
}

static void
ibload(Ib *b, int width, int dstreg, long disp)
{
	Inst *in;

	in = ibadd(b, AMOV, width);
	in->dst.type = Dreg; in->dst.reg = dstreg;
	in->src.type = Dmem; in->src.reg = Rbp; in->src.ival = disp;
}

static void
ibstore(Ib *b, int width, long disp, int srcreg)
{
	Inst *in;

	in = ibadd(b, AMOV, width);
	in->dst.type = Dmem; in->dst.reg = Rbp; in->dst.ival = disp;
	in->src.type = Dreg; in->src.reg = srcreg;
}

static void
ibjump(Ib *b, int op, long label)
{
	Inst *in;

	in = ibadd(b, op, 0);
	in->dst.type = Dlabel; in->dst.ival = label;
}

static void
iblabel(Ib *b, long label)
{
	ibjump(b, ALABEL, label);
}

static void
ibrun(Ib *b, const char *path, int wantexit)
{
	unsigned char code[256];
	long n;

	n = six_encode(b->insts, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "control-flow chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0, "elf64write succeeded");
	runandcheck(path, wantexit);
	unlink((char*)path);
}

/* An unconditional jump to the immediately following block is redundant.
 * Keep consecutive alias labels at the same resolved byte offset. */
static void
test_jump_to_next_block(void)
{
	Ib b;
	unsigned char code[32];
	long n;

	ibinit(&b);
	ibjump(&b, AJMP, 0);
	iblabel(&b, 0);
	iblabel(&b, 1);
	ibconst(&b, AMOV, 4, Rdi, 42);
	ibconst(&b, AMOV, 4, Rax, 60);
	ibadd(&b, ASYSCALL, 0);
	n = six_encode(b.insts, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 12, "jump to next block omitted from encoded size");
	expect(elf64write("/tmp/test_six_jmp_next", code, n, 0, 0, 0,
		Elf64MachineX86_64) == 0, "next-block jump executable written");
	runandcheck("/tmp/test_six_jmp_next", 42);
	unlink("/tmp/test_six_jmp_next");
}

static void
test_push_pop_memory_effect(void)
{
	Ib b;
	Inst *in;
	unsigned char code[32];
	long n;

	ibinit(&b);
	in = ibadd(&b, APUSH, 0); in->dst.type = Dreg; in->dst.reg = Rdx;
	in = ibadd(&b, APOP, 0); in->dst.type = Dreg; in->dst.reg = Rdx;
	ibconst(&b, AMOV, 4, Rdi, 42);
	ibconst(&b, AMOV, 4, Rax, 60);
	ibadd(&b, ASYSCALL, 0);
	n = six_encode(b.insts, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 14, "same-register adjacent push/pop preserves stack write");
	expect(elf64write("/tmp/test_six_pushpop_same", code, n, 0, 0, 0,
		Elf64MachineX86_64) == 0, "same-register push/pop executable written");
	runandcheck("/tmp/test_six_pushpop_same", 42);
	unlink("/tmp/test_six_pushpop_same");

	ibinit(&b);
	ibconst(&b, AMOV, 4, Rax, 42);
	in = ibadd(&b, APUSH, 0); in->dst.type = Dreg; in->dst.reg = Rax;
	in = ibadd(&b, APOP, 0); in->dst.type = Dreg; in->dst.reg = Rbx;
	ibreg(&b, AMOV, 4, Rdi, Rbx);
	ibconst(&b, AMOV, 4, Rax, 60);
	ibadd(&b, ASYSCALL, 0);
	n = six_encode(b.insts, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 16, "different-register push/pop retains stack operation");
	expect(elf64write("/tmp/test_six_pushpop_move", code, n, 0, 0, 0,
		Elf64MachineX86_64) == 0, "different-register push/pop executable written");
	runandcheck("/tmp/test_six_pushpop_move", 42);
	unlink("/tmp/test_six_pushpop_move");

	ibinit(&b);
	in = ibadd(&b, APUSH, 0); in->dst.type = Dreg; in->dst.reg = Rdx;
	iblabel(&b, 0); /* A label may be a control-flow entry point. */
	in = ibadd(&b, APOP, 0); in->dst.type = Dreg; in->dst.reg = Rdx;
	ibconst(&b, AMOV, 4, Rdi, 42);
	ibconst(&b, AMOV, 4, Rax, 60);
	ibadd(&b, ASYSCALL, 0);
	n = six_encode(b.insts, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n == 14, "labeled same-register push/pop is retained");
	expect(elf64write("/tmp/test_six_pushpop_label", code, n, 0, 0, 0,
		Elf64MachineX86_64) == 0, "labeled push/pop executable written");
	runandcheck("/tmp/test_six_pushpop_label", 42);
	unlink("/tmp/test_six_pushpop_label");
}

/* if(x > y) exit(1); else exit(2); - x=5, y=3, want 1. Exercises
 * ACMP + AJLE (the inverted branch skipping the then-arm) + AJMP
 * (skipping the else-arm) + ALABEL, both forward jumps. */
static void
test_if_else(void)
{
	Ib b;
	enum { Lelse = 0, Lend = 1 };

	ibinit(&b);
	ibreg(&b, APUSH, 0, Rbp, 0);
	ibreg(&b, AMOV, 8, Rbp, Rsp);
	ibconst(&b, ASUBI, 8, Rsp, 16);

	ibconst(&b, AMOV, 4, Rax, 5);
	ibstore(&b, 4, -4, Rax);	/* x = 5 */
	ibconst(&b, AMOV, 4, Rax, 3);
	ibstore(&b, 4, -8, Rax);	/* y = 3 */

	ibload(&b, 4, Rax, -4);
	ibload(&b, 4, Rcx, -8);
	ibreg(&b, ACMP, 4, Rax, Rcx);
	ibjump(&b, AJLE, Lelse);	/* !(x > y) -> else */

	ibconst(&b, AMOV, 4, Rdi, 1);
	ibjump(&b, AJMP, Lend);

	iblabel(&b, Lelse);
	ibconst(&b, AMOV, 4, Rdi, 2);

	iblabel(&b, Lend);
	ibconst(&b, AMOV, 4, Rax, 60);
	ibadd(&b, ASYSCALL, 0);

	ibrun(&b, "/tmp/test_six_ifelse", 1);
}

/* sum=0; i=1; while(i<=5){ sum=sum+i; i=i+1; } exit(sum); want 15.
 * Exercises a BACKWARD jump (AJMP to the loop's own top, defined
 * before it) alongside the forward one (AJGT out of the loop). */
static void
test_while_loop(void)
{
	Ib b;
	enum { Ltop = 0, Lend = 1 };

	ibinit(&b);
	ibreg(&b, APUSH, 0, Rbp, 0);
	ibreg(&b, AMOV, 8, Rbp, Rsp);
	ibconst(&b, ASUBI, 8, Rsp, 16);

	ibconst(&b, AMOV, 4, Rax, 0);
	ibstore(&b, 4, -4, Rax);	/* sum = 0 */
	ibconst(&b, AMOV, 4, Rax, 1);
	ibstore(&b, 4, -8, Rax);	/* i = 1 */

	iblabel(&b, Ltop);
	ibload(&b, 4, Rax, -8);
	ibconst(&b, AMOV, 4, Rcx, 5);
	ibreg(&b, ACMP, 4, Rax, Rcx);
	ibjump(&b, AJGT, Lend);		/* i > 5 -> done */

	ibload(&b, 4, Rax, -4);
	ibload(&b, 4, Rcx, -8);
	ibreg(&b, AADD, 4, Rax, Rcx);
	ibstore(&b, 4, -4, Rax);	/* sum += i */

	ibload(&b, 4, Rax, -8);
	ibconst(&b, AMOV, 4, Rcx, 1);
	ibreg(&b, AADD, 4, Rax, Rcx);
	ibstore(&b, 4, -8, Rax);	/* i += 1 */

	ibjump(&b, AJMP, Ltop);

	iblabel(&b, Lend);
	ibload(&b, 4, Rdi, -4);
	ibconst(&b, AMOV, 4, Rax, 60);
	ibadd(&b, ASYSCALL, 0);

	ibrun(&b, "/tmp/test_six_while", 15);
}

/*
 * mov eax, 17 ; mov [0x600000], eax ; mov edi, [0x600000] ; mov eax,60
 * ; syscall - a real Dabs store followed by a Dabs load, both against
 * the same global address, run through a real two-segment ELF64 (see
 * elf64.c's own Elf64DataBase) - exit code 17 only comes back right if
 * BOTH the write and the read-back actually reached the SAME real
 * memory the kernel mapped for the data segment, not two different
 * places (or nowhere at all).
 */
static void
test_global_abs(void)
{
	Inst i1, i2, i3, i4, i5;
	unsigned char code[64];
	unsigned char data[4];
	long n;
	const char *path = "/tmp/test_six_global";

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 4;
	i1.dst.type = Dreg; i1.dst.reg = Rax;
	i1.src.type = Dconst; i1.src.ival = 17;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 4;
	i2.dst.type = Dabs; i2.dst.ival = 0x600000;
	i2.src.type = Dreg; i2.src.reg = Rax;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = AMOV; i3.width = 4;
	i3.dst.type = Dreg; i3.dst.reg = Rdi;
	i3.src.type = Dabs; i3.src.ival = 0x600000;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AMOV; i4.width = 4;
	i4.dst.type = Dreg; i4.dst.reg = Rax;
	i4.src.type = Dconst; i4.src.ival = 60;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = ASYSCALL;
	i5.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "global store/load chain encoded");
	memset(data, 0, sizeof data);	/* real content never read - only proves size>0 reserves the page */
	expect(elf64write((char*)path, code, n, 0, data, sizeof data, Elf64MachineX86_64) == 0,
		"elf64write with global store/load chain succeeded");
	runandcheck(path, 17);
	unlink(path);
}

/*
 * mov rax, 0x600000 ; mov ecx, 55 ; mov [rax], ecx ; mov edx, [rax] ;
 * mov edi, edx ; mov eax, 60 ; syscall - a real pointer dereference
 * (store through, then load back through, an arbitrary BASE register,
 * not RBP - native.c's own OIND) against a real two-segment ELF64
 * (elf64.c). Exit code 55 only comes back right if Dmem's own base
 * register (asm6.c's encmem(), generalized this session - see its own
 * header note) is honored for real instead of the hardcoded Rbp every
 * earlier test here happened to use.
 */
static void
test_deref_arbitrary_base(void)
{
	Inst i1, i2, i3, i4, i5, i6, i7;
	unsigned char code[64];
	unsigned char data[4];
	long n;
	const char *path = "/tmp/test_six_deref";

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 8;
	i1.dst.type = Dreg; i1.dst.reg = Rax;
	i1.src.type = Dconst; i1.src.ival = 0x600000;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 4;
	i2.dst.type = Dreg; i2.dst.reg = Rcx;
	i2.src.type = Dconst; i2.src.ival = 55;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = AMOV; i3.width = 4;
	i3.dst.type = Dmem; i3.dst.reg = Rax; i3.dst.ival = 0;
	i3.src.type = Dreg; i3.src.reg = Rcx;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AMOV; i4.width = 4;
	i4.dst.type = Dreg; i4.dst.reg = Rdx;
	i4.src.type = Dmem; i4.src.reg = Rax; i4.src.ival = 0;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = AMOV; i5.width = 4;
	i5.dst.type = Dreg; i5.dst.reg = Rdi;
	i5.src.type = Dreg; i5.src.reg = Rdx;
	i5.next = &i6;

	memset(&i6, 0, sizeof i6);
	i6.op = AMOV; i6.width = 4;
	i6.dst.type = Dreg; i6.dst.reg = Rax;
	i6.src.type = Dconst; i6.src.ival = 60;
	i6.next = &i7;

	memset(&i7, 0, sizeof i7);
	i7.op = ASYSCALL;
	i7.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "arbitrary-base dereference chain encoded");
	memset(data, 0, sizeof data);
	expect(elf64write((char*)path, code, n, 0, data, sizeof data, Elf64MachineX86_64) == 0,
		"elf64write with arbitrary-base dereference chain succeeded");
	runandcheck(path, 55);
	unlink(path);
}

/*
 * push rbp ; mov rbp,rsp ; sub rsp,16 ; mov eax,77 ; mov [rbp-4],eax ;
 * lea rcx,[rbp-4] ; mov edx,[rcx] ; mov edi,edx ; mov eax,60 ; syscall
 * - a real local variable's address (native.c's own OADDR, ALEA -
 * this session's own addition) computed and then immediately
 * dereferenced back through it (OIND) - exit code 77 only comes back
 * right if LEA computed rbp-4's REAL runtime address (not some
 * encoding mistake that happens to look right in isolation) and the
 * later [rcx] load actually followed it.
 */
static void
test_lea_and_deref(void)
{
	Inst i1, i2, i3, i4, i5, i6, i7, i8, i9, i10;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_lea";

	memset(&i1, 0, sizeof i1);
	i1.op = APUSH; i1.dst.type = Dreg; i1.dst.reg = Rbp;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 8;
	i2.dst.type = Dreg; i2.dst.reg = Rbp;
	i2.src.type = Dreg; i2.src.reg = Rsp;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = ASUBI; i3.width = 8;
	i3.dst.type = Dreg; i3.dst.reg = Rsp;
	i3.src.type = Dconst; i3.src.ival = 16;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AMOV; i4.width = 4;
	i4.dst.type = Dreg; i4.dst.reg = Rax;
	i4.src.type = Dconst; i4.src.ival = 77;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = AMOV; i5.width = 4;
	i5.dst.type = Dmem; i5.dst.reg = Rbp; i5.dst.ival = -4;
	i5.src.type = Dreg; i5.src.reg = Rax;
	i5.next = &i6;

	memset(&i6, 0, sizeof i6);
	i6.op = ALEA; i6.width = 8;
	i6.dst.type = Dreg; i6.dst.reg = Rcx;
	i6.src.type = Dmem; i6.src.reg = Rbp; i6.src.ival = -4;
	i6.next = &i7;

	memset(&i7, 0, sizeof i7);
	i7.op = AMOV; i7.width = 4;
	i7.dst.type = Dreg; i7.dst.reg = Rdx;
	i7.src.type = Dmem; i7.src.reg = Rcx; i7.src.ival = 0;
	i7.next = &i8;

	memset(&i8, 0, sizeof i8);
	i8.op = AMOV; i8.width = 4;
	i8.dst.type = Dreg; i8.dst.reg = Rdi;
	i8.src.type = Dreg; i8.src.reg = Rdx;
	i8.next = &i9;

	memset(&i9, 0, sizeof i9);
	i9.op = AMOV; i9.width = 4;
	i9.dst.type = Dreg; i9.dst.reg = Rax;
	i9.src.type = Dconst; i9.src.ival = 60;
	i9.next = &i10;

	memset(&i10, 0, sizeof i10);
	i10.op = ASYSCALL;
	i10.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "lea+deref chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0,
		"elf64write with lea+deref chain succeeded");
	runandcheck(path, 77);
	unlink(path);
}

/*
 * mov eax,-1 ; mov ecx,1 ; cmp eax,ecx ; jhi L1 ; mov edi,0 ; jmp L2 ;
 * L1: mov edi,1 ; L2: mov eax,60 ; syscall - proves AJHI really tests
 * the UNSIGNED flag (CF), not the signed one (native.c's own OHI):
 * -1 (0xffffffff as unsigned - by far the biggest possible 32-bit
 * value) really is "above" 1 unsigned, even though it's obviously
 * LESS as a signed comparison - if this used AJGT (signed >) by
 * mistake instead, the exit code would come back 0, not 1.
 */
static void
test_unsigned_jump(void)
{
	Inst i1, i2, i3, i4, i5, i6, i7, i8, i9, i10, i11;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_uns";
	long l1, l2;

	l1 = 0;
	l2 = 1;

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 4;
	i1.dst.type = Dreg; i1.dst.reg = Rax;
	i1.src.type = Dconst; i1.src.ival = -1;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 4;
	i2.dst.type = Dreg; i2.dst.reg = Rcx;
	i2.src.type = Dconst; i2.src.ival = 1;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = ACMP; i3.width = 4;
	i3.dst.type = Dreg; i3.dst.reg = Rax;
	i3.src.type = Dreg; i3.src.reg = Rcx;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AJHI;
	i4.dst.type = Dlabel; i4.dst.ival = l1;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = AMOV; i5.width = 4;
	i5.dst.type = Dreg; i5.dst.reg = Rdi;
	i5.src.type = Dconst; i5.src.ival = 0;
	i5.next = &i6;

	memset(&i6, 0, sizeof i6);
	i6.op = AJMP;
	i6.dst.type = Dlabel; i6.dst.ival = l2;
	i6.next = &i7;

	memset(&i7, 0, sizeof i7);
	i7.op = ALABEL;
	i7.dst.type = Dlabel; i7.dst.ival = l1;
	i7.next = &i8;

	memset(&i8, 0, sizeof i8);
	i8.op = AMOV; i8.width = 4;
	i8.dst.type = Dreg; i8.dst.reg = Rdi;
	i8.src.type = Dconst; i8.src.ival = 1;
	i8.next = &i9;

	memset(&i9, 0, sizeof i9);
	i9.op = ALABEL;
	i9.dst.type = Dlabel; i9.dst.ival = l2;
	i9.next = &i10;

	memset(&i10, 0, sizeof i10);
	i10.op = AMOV; i10.width = 4;
	i10.dst.type = Dreg; i10.dst.reg = Rax;
	i10.src.type = Dconst; i10.src.ival = 60;
	i10.next = &i11;

	memset(&i11, 0, sizeof i11);
	i11.op = ASYSCALL;
	i11.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "unsigned-jump chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0,
		"elf64write with unsigned-jump chain succeeded");
	runandcheck(path, 1);
	unlink(path);
}

/*
 * mov rbx,0 ; mov rdi,0 ; mov dil,66 ; mov eax,60 ; syscall - a real
 * byte-width immediate MOV (native.c's own instwidth(), width==1)
 * into RDI specifically, not some other register, to prove REX is
 * genuinely being emitted (encregreg()/asm6.c's own note): without
 * it, encoding 7 in a byte context means legacy BH (bits 8-15 of
 * RBX), not DIL (RDI's real low byte) - if that bug were present,
 * this would silently write into RBX instead (left untouched, still
 * 0) and RDI would stay 0 too, exiting 0, not 66.
 */
static void
test_byte_imm(void)
{
	Inst i1, i2, i3, i4, i5;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_byteimm";

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 8;
	i1.dst.type = Dreg; i1.dst.reg = Rbx;
	i1.src.type = Dconst; i1.src.ival = 0;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 8;
	i2.dst.type = Dreg; i2.dst.reg = Rdi;
	i2.src.type = Dconst; i2.src.ival = 0;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = AMOV; i3.width = 1;
	i3.dst.type = Dreg; i3.dst.reg = Rdi;
	i3.src.type = Dconst; i3.src.ival = 66;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AMOV; i4.width = 4;
	i4.dst.type = Dreg; i4.dst.reg = Rax;
	i4.src.type = Dconst; i4.src.ival = 60;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = ASYSCALL;
	i5.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "byte-immediate chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0,
		"elf64write with byte-immediate chain succeeded");
	runandcheck(path, 66);
	unlink(path);
}

/*
 * push rbp ; mov rbp,rsp ; sub rsp,16 ; mov dil,66 (into a scratch
 * register first, same reasoning as test_byte_imm) ; mov [rbp-1],dil
 * (byte STORE, encmem()'s own width==1 path) ; mov sil,0 ; mov
 * sil,[rbp-1] (byte LOAD back, into a DIFFERENT register - Rsi,
 * encoding 6, legacy DH without REX - proves the load side needs REX
 * too, not just the store side) ; mov edi,esi ; mov eax,60 ; syscall.
 * Only the low byte at rbp-1 is ever touched - proves a real byte-
 * granularity memory access, not accidentally a wider one that would
 * also disturb rbp-2..rbp-4.
 */
static void
test_byte_mem(void)
{
	Inst i1, i2, i3, i4, i5, i6, i7, i8, i9, i10;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_bytemem";

	memset(&i1, 0, sizeof i1);
	i1.op = APUSH; i1.dst.type = Dreg; i1.dst.reg = Rbp;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 8;
	i2.dst.type = Dreg; i2.dst.reg = Rbp;
	i2.src.type = Dreg; i2.src.reg = Rsp;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = ASUBI; i3.width = 8;
	i3.dst.type = Dreg; i3.dst.reg = Rsp;
	i3.src.type = Dconst; i3.src.ival = 16;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AMOV; i4.width = 1;
	i4.dst.type = Dreg; i4.dst.reg = Rdi;
	i4.src.type = Dconst; i4.src.ival = 66;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = AMOV; i5.width = 1;
	i5.dst.type = Dmem; i5.dst.reg = Rbp; i5.dst.ival = -1;
	i5.src.type = Dreg; i5.src.reg = Rdi;
	i5.next = &i6;

	memset(&i6, 0, sizeof i6);
	i6.op = AMOV; i6.width = 8;
	i6.dst.type = Dreg; i6.dst.reg = Rsi;
	i6.src.type = Dconst; i6.src.ival = 0;
	i6.next = &i7;

	memset(&i7, 0, sizeof i7);
	i7.op = AMOV; i7.width = 1;
	i7.dst.type = Dreg; i7.dst.reg = Rsi;
	i7.src.type = Dmem; i7.src.reg = Rbp; i7.src.ival = -1;
	i7.next = &i8;

	memset(&i8, 0, sizeof i8);
	i8.op = AMOV; i8.width = 4;
	i8.dst.type = Dreg; i8.dst.reg = Rdi;
	i8.src.type = Dreg; i8.src.reg = Rsi;
	i8.next = &i9;

	memset(&i9, 0, sizeof i9);
	i9.op = AMOV; i9.width = 4;
	i9.dst.type = Dreg; i9.dst.reg = Rax;
	i9.src.type = Dconst; i9.src.ival = 60;
	i9.next = &i10;

	memset(&i10, 0, sizeof i10);
	i10.op = ASYSCALL;
	i10.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "byte-memory chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0,
		"elf64write with byte-memory chain succeeded");
	runandcheck(path, 66);
	unlink(path);
}

/*
 * mov eax,17 ; mov ecx,5 ; cdq ; idiv ecx ; mov edi,eax ; mov eax,60 ;
 * syscall - a real 17/5 (quotient 3, remainder 2 - both DIFFERENT
 * from each other and from either operand, so a wrong opcode/ModRM
 * here would show up as a wrong exit code, not an accidental pass).
 * Proves ACWD (CDQ - sign-extends EAX into EDX:EAX BEFORE the
 * divide) actually ran: skipping it would leave EDX as whatever
 * garbage preceded this code, and IDIV would almost certainly fault
 * (#DE, quotient overflow) or return nonsense instead of 3.
 */
static void
test_idiv(void)
{
	Inst i1, i2, i3, i4, i5, i6, i7;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_idiv";

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 4;
	i1.dst.type = Dreg; i1.dst.reg = Rax;
	i1.src.type = Dconst; i1.src.ival = 17;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOV; i2.width = 4;
	i2.dst.type = Dreg; i2.dst.reg = Rcx;
	i2.src.type = Dconst; i2.src.ival = 5;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = ACWD; i3.width = 4;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = AIDIV; i4.width = 4;
	i4.dst.type = Dreg; i4.dst.reg = Rcx;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = AMOV; i5.width = 4;
	i5.dst.type = Dreg; i5.dst.reg = Rdi;
	i5.src.type = Dreg; i5.src.reg = Rax;
	i5.next = &i6;

	memset(&i6, 0, sizeof i6);
	i6.op = AMOV; i6.width = 4;
	i6.dst.type = Dreg; i6.dst.reg = Rax;
	i6.src.type = Dconst; i6.src.ival = 60;
	i6.next = &i7;

	memset(&i7, 0, sizeof i7);
	i7.op = ASYSCALL;
	i7.next = 0;

	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
	expect(n > 0, "idiv chain encoded");
	expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0,
		"elf64write with idiv chain succeeded");
	runandcheck(path, 3);
	unlink(path);
}

/*
 * mov eax,-1 ; movsxd rax,eax ; mov rcx,-1 ; cmp rax,rcx ; je L1 ;
 * mov edi,0 ; jmp L2 ; L1: mov edi,1 ; L2: mov eax,60 ; syscall - a
 * real 32-bit -1 (0xffffffff) SIGN-extended into a 64-bit register
 * genuinely has to become 0xffffffffffffffff (equal to a real 64-bit
 * -1) to pass - if AMOVSXD were wrongly just a plain zero-extending
 * mov instead of the real MOVSXD opcode, RAX would be
 * 0x00000000ffffffff, not equal, and this would exit 0 instead of 1.
 */
static void
test_movsxd(void)
{
	Inst i1, i2, i3, i4, i5, i6, i7, i8, i9;
	unsigned char code[64];
	long n;
	const char *path = "/tmp/test_six_movsxd";
	long l1, l2;

	l1 = 0;
	l2 = 1;

	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 4;
	i1.dst.type = Dreg; i1.dst.reg = Rax;
	i1.src.type = Dconst; i1.src.ival = -1;
	i1.next = &i2;

	memset(&i2, 0, sizeof i2);
	i2.op = AMOVSXD; i2.width = 8;
	i2.dst.type = Dreg; i2.dst.reg = Rax;
	i2.src.type = Dreg; i2.src.reg = Rax;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = AMOV; i3.width = 8;
	i3.dst.type = Dreg; i3.dst.reg = Rcx;
	i3.src.type = Dconst; i3.src.ival = -1;
	i3.next = &i4;

	memset(&i4, 0, sizeof i4);
	i4.op = ACMP; i4.width = 8;
	i4.dst.type = Dreg; i4.dst.reg = Rax;
	i4.src.type = Dreg; i4.src.reg = Rcx;
	i4.next = &i5;

	memset(&i5, 0, sizeof i5);
	i5.op = AJEQ;
	i5.dst.type = Dlabel; i5.dst.ival = l1;
	i5.next = &i6;

	memset(&i6, 0, sizeof i6);
	i6.op = AMOV; i6.width = 4;
	i6.dst.type = Dreg; i6.dst.reg = Rdi;
	i6.src.type = Dconst; i6.src.ival = 0;
	i6.next = &i7;

	memset(&i7, 0, sizeof i7);
	i7.op = AJMP;
	i7.dst.type = Dlabel; i7.dst.ival = l2;
	i7.next = &i8;

	memset(&i8, 0, sizeof i8);
	i8.op = ALABEL;
	i8.dst.type = Dlabel; i8.dst.ival = l1;
	i8.next = &i9;

	memset(&i9, 0, sizeof i9);
	i9.op = AMOV; i9.width = 4;
	i9.dst.type = Dreg; i9.dst.reg = Rdi;
	i9.src.type = Dconst; i9.src.ival = 1;

	{
		Inst i10, i11, i12;

		i9.next = &i10;
		memset(&i10, 0, sizeof i10);
		i10.op = ALABEL;
		i10.dst.type = Dlabel; i10.dst.ival = l2;
		i10.next = &i11;

		memset(&i11, 0, sizeof i11);
		i11.op = AMOV; i11.width = 4;
		i11.dst.type = Dreg; i11.dst.reg = Rax;
		i11.src.type = Dconst; i11.src.ival = 60;
		i11.next = &i12;

		memset(&i12, 0, sizeof i12);
		i12.op = ASYSCALL;
		i12.next = 0;

		n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, 0, 0, 0, 0);
		expect(n > 0, "movsxd chain encoded");
		expect(elf64write((char*)path, code, n, 0, 0, 0, Elf64MachineX86_64) == 0,
			"elf64write with movsxd chain succeeded");
		runandcheck(path, 1);
		unlink(path);
	}
}

/*
 * Validates six_encode()'s own reloc-producing path (this session's
 * cross-file linking work - see six.h's own note on Adres->sym/Reloc)
 * in isolation, no native.c/obj6.c involved: a Dabs operand carrying
 * `sym` instead of a real address (an external global's read - real
 * lapi.c's own `luaT_typenames_[...]`, the bug that started this),
 * and an ACALL to a label id that's NEVER given an ALABEL in this
 * chain but IS listed in externlabel[] (a call to a function this
 * file never defines - real cross-file linking's other half). Both
 * must: (a) still encode successfully, not fail the way an ordinary
 * unresolved label already correctly does; (b) leave a real ZERO
 * placeholder at the fixup site, not garbage/uninitialized bytes -
 * link.c's own future patch step only ever ADDS its resolved value
 * on top; (c) report back the exact byte offset/symbol name/reloc
 * type a linker needs, at exactly the LAST 4 bytes of the
 * instruction's own encoding (every encXXX() function in this file
 * already writes its disp32/rel32 there - see six.h's own note on why
 * that uniform shape is what makes "offset = pc+len-4" always right,
 * with no per-opcode special casing needed here or in asm6.c itself).
 */
static void
test_relocations(void)
{
	Inst i1, i2, i3;
	unsigned char code[32];
	long n, externlabel[1];
	char *externname[1];
	Reloc relocs[8];
	int nrelocs;

	/* mov eax, [externglobal] - Dabs, sym set instead of a real ival. */
	memset(&i1, 0, sizeof i1);
	i1.op = AMOV; i1.width = 4;
	i1.dst.type = Dreg; i1.dst.reg = Rax;
	i1.src.type = Dabs; i1.src.sym = "externglobal";
	i1.next = &i2;

	/* call externfunc - label id 5, never given an ALABEL below. */
	memset(&i2, 0, sizeof i2);
	i2.op = ACALL;
	i2.dst.type = Dlabel; i2.dst.ival = 5;
	i2.next = &i3;

	memset(&i3, 0, sizeof i3);
	i3.op = ARET;
	i3.next = 0;

	externlabel[0] = 5;
	externname[0] = "externfunc";

	n = six_encode(&i1, code, sizeof code, -1, 0,
		externlabel, externname, 1, relocs, 8, &nrelocs, 0);
	expect(n > 0, "chain with external references encoded rather than failing");
	expect(nrelocs == 2, "two relocations recorded");
	if(nrelocs == 2){
		/* i1: opcode+ModRM+SIB+disp32, no REX (width 4, Rax<R8) = 7
		 * bytes total - disp32 (the reloc site) is its last 4, [3,7). */
		expect(relocs[0].offset == 3, "data reloc offset points at the disp32 field");
		expect(strcmp(relocs[0].name, "externglobal") == 0, "data reloc names the right symbol");
		expect(relocs[0].type == RelAbs32, "data reloc uses RelAbs32");

		/* i2 starts at pc=7 (right after i1), CALL rel32 is 5 bytes,
		 * rel32 (the reloc site) is its last 4, [8,12). */
		expect(relocs[1].offset == 8, "call reloc offset points at the rel32 field");
		expect(strcmp(relocs[1].name, "externfunc") == 0, "call reloc names the right symbol");
		expect(relocs[1].type == RelPC32, "call reloc uses RelPC32");
	}
	expect(code[3]==0 && code[4]==0 && code[5]==0 && code[6]==0, "data reloc site left zeroed");
	expect(code[8]==0 && code[9]==0 && code[10]==0 && code[11]==0, "call reloc site left zeroed");

	/* Same chain but withOUT id 5 listed in externlabel[] - an
	 * unresolved label that ISN'T a legitimate extern reference is
	 * still a real bug, exactly like before this session. */
	n = six_encode(&i1, code, sizeof code, -1, 0, 0, 0, 0, relocs, 8, &nrelocs, 0);
	expect(n < 0, "unresolved label NOT listed as extern still fails");
}

static void
test_liveness_cfg(void)
{
	Inst x[8];
	int i;
	unsigned long long rax, rcx, rdx, rdi;

	for(i = 0; i < 8; i++){
		memset(&x[i], 0, sizeof x[i]);
		if(i+1 < 8)
			x[i].next = &x[i+1];
	}
	rax = 1ULL << Rax; rcx = 1ULL << Rcx;
	rdx = 1ULL << Rdx; rdi = 1ULL << Rdi;
	x[0].op=AMOV; x[0].dst.type=Dreg; x[0].dst.reg=Rax; x[0].src.type=Dconst;
	x[1].op=ACMP; x[1].dst.type=Dreg; x[1].dst.reg=Rax; x[1].src.type=Dreg; x[1].src.reg=Rcx;
	x[2].op=AJEQ; x[2].dst.type=Dlabel; x[2].dst.ival=10;
	x[3].op=AMOV; x[3].dst.type=Dreg; x[3].dst.reg=Rdx; x[3].src.type=Dreg; x[3].src.reg=Rax;
	x[4].op=AJMP; x[4].dst.type=Dlabel; x[4].dst.ival=11;
	x[5].op=ALABEL; x[5].dst.type=Dlabel; x[5].dst.ival=10;
	x[6].op=AMOV; x[6].dst.type=Dreg; x[6].dst.reg=Rdx; x[6].src.type=Dreg; x[6].src.reg=Rcx;
	x[7].op=ALABEL; x[7].dst.type=Dlabel; x[7].dst.ival=11;
	/* Make the join consume both its incoming value and a value live
	 * through the complete diamond. */
	{
		Inst add;
		memset(&add, 0, sizeof add);
		add.op=AADD; add.dst.type=Dreg; add.dst.reg=Rdi;
		add.src.type=Dreg; add.src.reg=Rdx;
		x[7].next = &add;
		expect(six_liveness(&x[0]) == 9, "liveness counted CFG instructions");
		expect((x[1].use & (rax|rcx)) == (rax|rcx), "compare use set");
		expect((x[2].liveout & (rax|rcx|rdi)) == (rax|rcx|rdi), "branch unioned both successors");
		expect((x[3].livein & (rax|rdi)) == (rax|rdi), "fallthrough arm live-in");
		expect((x[5].livein & (rcx|rdi)) == (rcx|rdi), "taken arm live-in");
		expect((add.livein & (rdx|rdi)) == (rdx|rdi), "join use set is live-in");
	}
}

static void
test_liveness_call_classes(void)
{
	Inst x[6];
	int i;

	for(i = 0; i < 6; i++){
		memset(&x[i], 0, sizeof x[i]);
		if(i+1 < 6)
			x[i].next = &x[i+1];
	}
	x[0].op=AMOV; x[0].dst.type=Dreg; x[0].dst.reg=Rbx; x[0].src.type=Dconst;
	x[1].op=AMOV; x[1].dst.type=Dreg; x[1].dst.reg=R10; x[1].src.type=Dconst;
	x[2].op=ACALL; x[2].dst.type=Dlabel; x[2].dst.ival=20;
	x[2].calluse=SIX_GPR(Rdi);
	x[3].op=AADD; x[3].dst.type=Dreg; x[3].dst.reg=Rdi; x[3].src.type=Dreg; x[3].src.reg=Rbx;
	x[4].op=AADD; x[4].dst.type=Dreg; x[4].dst.reg=Rdi; x[4].src.type=Dreg; x[4].src.reg=R10;
	x[5].op=ARET;

	expect(six_liveness(&x[0]) == 6, "call-class liveness counted instructions");
	expect((x[2].def & SIX_SYSV_CALLER_GP) == SIX_SYSV_CALLER_GP,
		"call defines every caller-saved GP register");
	expect((x[2].def & SIX_SYSV_CALLER_XMM) == SIX_SYSV_CALLER_XMM,
		"call defines every caller-saved XMM register");
	expect((x[2].def & SIX_GPR(Rbx)) == 0, "call preserves callee-saved RBX");
	expect((x[2].use & SIX_GPR(Rdi)) != 0 && (x[2].use & SIX_GPR(Rsi)) == 0,
		"call uses its exact argument-register mask");
	expect((x[2].liveout & SIX_GPR(R10)) != 0, "caller-saved value is live after call");
	expect((x[2].livein & SIX_GPR(R10)) == 0, "call clobber kills caller-saved value");
	expect((x[2].livein & SIX_GPR(Rbx)) != 0, "callee-saved value propagates across call");
	expect((SIX_SYSV_CALLER_GP & SIX_SYSV_CALLEE_GP) == 0,
		"SysV GP register classes are disjoint");
	expect((SIX_RESERVED_GP & (SIX_GPR(Rsp)|SIX_GPR(Rbp))) == SIX_RESERVED_GP,
		"stack and frame pointers are reserved");
}

/* Indexed memory and immediate operands: the bytes alef-as gives the same
 * text (tests/cpus/x86_64/encodings). */
static void
test_index_and_immediate(void)
{
	static struct { const char *text, *bytes; Inst in; } t[] = {
		{ "mov rax,[rbx+rcx*4+8]", "488b848b08000000",
		  { .op = AMOV, .width = 8, .dst = { .type = Dreg, .reg = Rax },
		    .src = { .type = Dmem, .reg = Rbx, .index = Rcx, .scale = 4, .ival = 8 } } },
		{ "mov eax,[r12+r13*8-16]", "438b84ecf0ffffff",
		  { .op = AMOV, .width = 4, .dst = { .type = Dreg, .reg = Rax },
		    .src = { .type = Dmem, .reg = R12, .index = R13, .scale = 8, .ival = -16 } } },
		{ "mov [rbp+r9*1+0],r10b", "4688940d00000000",
		  { .op = AMOV, .width = 1, .dst = { .type = Dmem, .reg = Rbp, .index = R9, .scale = 1, .ival = 0 },
		    .src = { .type = Dreg, .reg = R10 } } },
		{ "mov rax,[r12+4]", "498b842404000000",
		  { .op = AMOV, .width = 8, .dst = { .type = Dreg, .reg = Rax },
		    .src = { .type = Dmem, .reg = R12, .index = 0, .scale = 0, .ival = 4 } } },
		{ "movsd xmm1,[rdx+r8*8+0]", "f2420f108cc200000000",
		  { .op = AMOVSD, .width = 8, .dst = { .type = Dreg, .reg = Xmm1 },
		    .src = { .type = Dmem, .reg = Rdx, .index = R8, .scale = 8, .ival = 0 } } },
		{ "lea rdi,[rax+rax*2+0]", "488dbc4000000000",
		  { .op = ALEA, .width = 8, .dst = { .type = Dreg, .reg = Rdi },
		    .src = { .type = Dmem, .reg = Rax, .index = Rax, .scale = 2, .ival = 0 } } },
		{ "add rax,5", "4881c005000000",
		  { .op = AADD, .width = 8, .dst = { .type = Dreg, .reg = Rax },
		    .src = { .type = Dconst, .ival = 5 } } },
		{ "cmp r9d,-7", "4181f9f9ffffff",
		  { .op = ACMP, .width = 4, .dst = { .type = Dreg, .reg = R9 },
		    .src = { .type = Dconst, .ival = -7 } } },
		{ "imul r10,1000", "4d69d2e8030000",
		  { .op = AIMUL, .width = 8, .dst = { .type = Dreg, .reg = R10 },
		    .src = { .type = Dconst, .ival = 1000 } } },
		{ "imul eax,3", "69c003000000",
		  { .op = AIMUL, .width = 4, .dst = { .type = Dreg, .reg = Rax },
		    .src = { .type = Dconst, .ival = 3 } } },
		{ "shl r11,3", "49c1e303",
		  { .op = ASHL, .width = 8, .dst = { .type = Dreg, .reg = R11 },
		    .src = { .type = Dconst, .ival = 3 } } },
		{ "sar eax,31", "c1f81f",
		  { .op = ASAR, .width = 4, .dst = { .type = Dreg, .reg = Rax },
		    .src = { .type = Dconst, .ival = 31 } } },
		{ "sar r9,63", "49c1f93f",
		  { .op = ASAR, .width = 8, .dst = { .type = Dreg, .reg = R9 },
		    .src = { .type = Dconst, .ival = 63 } } },
	};
	unsigned char got[32];
	char hex[65];
	unsigned long long use, def;
	long n;
	size_t k;
	int j;

	for(k = 0; k < sizeof t / sizeof t[0]; k++){
		n = six_encode(&t[k].in, got, sizeof got, -1, 0, 0, 0, 0, 0, 0, 0, 0);
		hex[0] = 0;
		for(j = 0; j < n; j++)
			sprintf(hex + 2*j, "%02x", got[j]);
		expect(strcmp(hex, t[k].bytes) == 0, t[k].text);
	}
	six_usedef(&t[0].in, &use, &def);
	expect(use == (SIX_GPR(Rbx)|SIX_GPR(Rcx)) && def == SIX_GPR(Rax), "an index is read");
	six_usedef(&t[10].in, &use, &def);
	expect(use == SIX_GPR(R11) && def == SIX_GPR(R11), "a constant shift leaves rcx alone");
}

int
main(void)
{
	test_index_and_immediate();
	test_matches_handwritten();
	test_asubi_rex();
	test_byte_rex();
	test_rex_width_matrix();
	test_rex_byte_parity_golden();
	test_self_move();
	test_add_runs();
	test_extended_reg();
	test_locals_and_mul();
	test_if_else();
	test_jump_to_next_block();
	test_push_pop_memory_effect();
	test_while_loop();
	test_global_abs();
	test_deref_arbitrary_base();
	test_lea_and_deref();
	test_unsigned_jump();
	test_byte_imm();
	test_byte_mem();
	test_idiv();
	test_movsxd();
	test_relocations();
	test_liveness_cfg();
	test_liveness_call_classes();
	printf("%d failures\n", failures);
	return failures != 0;
}
