/* Bare-metal / freestanding builds. Replaces tests/run-bare-tests.sh
 *
 * Usage: run_bare_tests <alefc> <alefinc> [cpm] [qemu-riscv64] [qemu-x86_64] [check_layout]
 */
#include "util.h"
#include "tr_local.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
fail(const char *msg)
{
	printf("FAIL: bare %s\n", msg);
	return 1;
}

static int
run_check(const char *check, int *status, char *const subargv[])
{
	char *av[16];
	int i, n;

	av[0] = (char *)check;
	for(n = 1, i = 0; subargv[i]; i++)
		av[n++] = subargv[i];
	av[n] = NULL;
	return tr_run(av, status, NULL);
}


int
main(int argc, char **argv)
{
	const char *alefc, *alefinc, *cpm, *qemu_rv, *qemu_x86, *check;
	char here[TR_MaxPath], work[TR_MaxPath];
	char mainl[TR_MaxPath], ex_x86[TR_MaxPath], ex_rv[TR_MaxPath], ex_z80[TR_MaxPath];
	char hello[TR_MaxPath], layout_data[TR_MaxPath];
	char path[TR_MaxPath], log[4096];
	char *sub[8];
	char *av[24];
	int status = 0, ran = 0, rc, ac;

	if(argc < 3){
		fprintf(stderr,
		    "usage: %s <alefc> <alefinc> [cpm] [qemu-riscv64] [qemu-x86_64] [check_layout]\n",
		    argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefinc = argv[2];
	cpm = (argc >= 4) ? argv[3] : "build/cpm";
	qemu_rv = (argc >= 5) ? argv[4] : "qemu-riscv64";
	qemu_x86 = (argc >= 6) ? argv[5] : "qemu-x86_64";
	check = (argc >= 7) ? argv[6] : "build/check_layout";

	if(!tr_copy(here, sizeof here, "tests/bare")
	|| tr_mkdtemp(work, sizeof work, "/tmp/alef-bare") != 0)
		return 2;
	tr_setenv("ALEFINC", alefinc);

	tr_join3(mainl, sizeof mainl, here, "/main.l", "");
	tr_join3(ex_x86, sizeof ex_x86, here, "/exit_x86_64.s", "");
	tr_join3(ex_rv, sizeof ex_rv, here, "/exit_riscv64.s", "");
	tr_join3(ex_z80, sizeof ex_z80, here, "/exit_z80.s", "");
	tr_join3(hello, sizeof hello, here, "/hello_z80.l", "");
	tr_join3(layout_data, sizeof layout_data, here, "/layout_data.l", "");

	/* x86_64 */
	tr_join3(path, sizeof path, work, "/x86", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-march=x86_64";
	av[ac++] = "-ffreestanding";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = mainl;
	av[ac++] = ex_x86;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("alefc x86_64");
	sub[0] = "nodynamic";
	sub[1] = path;
	sub[2] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("x86_64 executable has a dynamic section");
	if(tr_on_path(qemu_x86)){
		av[0] = (char *)qemu_x86;
		av[1] = path;
		av[2] = NULL;
		tr_run(av, &rc, NULL);
		if(rc != 42)
			return fail("x86_64 (exit != 42)");
		printf("ok: bare x86_64 (static ELF, exit 42)\n");
		ran++;
	}else
		printf("SKIP: bare x86_64 run (%s not found)\n", qemu_x86);

	tr_join3(path, sizeof path, work, "/x86.bin", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-march=x86_64";
	av[ac++] = "-ffreestanding";
	av[ac++] = "--format=bin";
	av[ac++] = "--org=0x100000";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = mainl;
	av[ac++] = ex_x86;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("alefc x86 bin");
	sub[0] = "at";
	sub[1] = path;
	sub[2] = "0";
	sub[3] = "e9";
	sub[4] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("x86_64 image does not start with jmp main");
	printf("ok: bare x86_64 (raw image starts with jmp main)\n");
	ran++;

	/* riscv64 */
	tr_join3(path, sizeof path, work, "/rv", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "--target=riscv64-unknown-elf";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = mainl;
	av[ac++] = ex_rv;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("alefc riscv64 elf");
	if(tr_on_path(qemu_rv)){
		av[0] = (char *)qemu_rv;
		av[1] = path;
		av[2] = NULL;
		tr_run(av, &rc, NULL);
		if(rc != 42)
			return fail("riscv64 (exit != 42)");
		printf("ok: bare riscv64 (static ELF, exit 42)\n");
		ran++;
	}else
		printf("SKIP: bare riscv64 run (%s not found)\n", qemu_rv);

	tr_join3(path, sizeof path, work, "/rv.bin", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-march=riscv64";
	av[ac++] = "-ffreestanding";
	av[ac++] = "-mstack=0x80100000";
	av[ac++] = "--format=bin";
	av[ac++] = "--org=0x80000000";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = mainl;
	av[ac++] = ex_rv;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("alefc riscv64 bin");
	sub[0] = "at";
	sub[1] = path;
	sub[2] = "0";
	sub[3] = "6f";
	sub[4] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("riscv64 image does not start with jal zero,main");
	printf("ok: bare riscv64 (raw image starts with jal zero,main)\n");
	ran++;

	/* z80 spellings */
	{
		char z80_p[TR_MaxPath], z80_t[TR_MaxPath], z80_a[TR_MaxPath], z80_e[TR_MaxPath];

		tr_join3(z80_p, sizeof z80_p, work, "/z80_p.bin", "");
		tr_join3(z80_t, sizeof z80_t, work, "/z80_t.bin", "");
		tr_join3(z80_a, sizeof z80_a, work, "/z80_a.bin", "");
		tr_join3(z80_e, sizeof z80_e, work, "/z80_e.bin", "");

		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "--target=z80-bare";
		av[ac++] = "-o";
		av[ac++] = z80_p;
		av[ac++] = mainl;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("z80-bare");

		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "--target=z80-unknown-none";
		av[ac++] = "-o";
		av[ac++] = z80_t;
		av[ac++] = mainl;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("z80-unknown-none");

		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "-march=z80";
		av[ac++] = "-mabi=bare";
		av[ac++] = "-o";
		av[ac++] = z80_a;
		av[ac++] = mainl;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("z80 mabi bare");

		sub[0] = "same";
		sub[1] = z80_p;
		sub[2] = z80_t;
		sub[3] = NULL;
		if(run_check(check, &rc, sub) != 0 || rc != 0)
			return fail("z80 --target=z80-bare and --target=...-none differ");
		sub[1] = z80_t;
		sub[2] = z80_a;
		if(run_check(check, &rc, sub) != 0 || rc != 0)
			return fail("z80 --target=...-none and -mabi=bare differ");
		printf("ok: bare z80 (product == *-unknown-none == -mabi=bare)\n");
		ran++;

		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "--target=z80-unknown-elf";
		av[ac++] = "-o";
		av[ac++] = z80_e;
		av[ac++] = mainl;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("z80-unknown-elf");
		sub[0] = "same";
		sub[1] = z80_p;
		sub[2] = z80_e;
		sub[3] = NULL;
		if(run_check(check, &rc, sub) != 0 || rc != 0)
			return fail("z80 --target=...-elf should match bare product image");
		printf("ok: bare z80 (--target=z80-unknown-elf ≡ product image)\n");
		ran++;
	}

	tr_join3(path, sizeof path, work, "/z80_0.bin", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "-march=z80";
	av[ac++] = "-ffreestanding";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = mainl;
	av[ac++] = ex_z80;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("z80 default bin");
	sub[0] = "at";
	sub[1] = path;
	sub[2] = "0";
	sub[3] = "310000c3";
	sub[4] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("z80 default image does not start with ld sp,0 / jp");
	printf("ok: bare z80 (default org 0, starts with ld sp,0 / jp main)\n");
	ran++;

	tr_join3(path, sizeof path, work, "/x86_p.bin", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "--target=amd64-bare";
	av[ac++] = "--org=0x100000";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = mainl;
	av[ac++] = ex_x86;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("amd64-bare");
	sub[0] = "at";
	sub[1] = path;
	sub[2] = "0";
	sub[3] = "e9";
	sub[4] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("amd64-bare image does not start with jmp main");
	printf("ok: bare amd64 (--target=amd64-bare → raw image)\n");
	ran++;

	tr_join3(path, sizeof path, work, "/rv_p.bin", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "--target=riscv64-bare";
	av[ac++] = "-mstack=0x80100000";
	av[ac++] = "--org=0x80000000";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = mainl;
	av[ac++] = ex_rv;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("riscv64-bare");
	sub[0] = "at";
	sub[1] = path;
	sub[2] = "0";
	sub[3] = "6f";
	sub[4] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("riscv64-bare image does not start with jal zero,main");
	printf("ok: bare riscv64 (--target=riscv64-bare → raw image)\n");
	ran++;

	if(tr_on_path(cpm)){
		char z80_0[TR_MaxPath], hello_bin[TR_MaxPath], z80_100[TR_MaxPath];
		char cpmout[TR_MaxPath];

		tr_join3(z80_0, sizeof z80_0, work, "/z80_0.bin", "");
		av[0] = (char *)cpm;
		av[1] = "-b";
		av[2] = z80_0;
		av[3] = NULL;
		tr_run_timeout(av, &rc, "/dev/null", 20);
		if(rc != 42)
			return fail("z80 (exit != 42)");
		printf("ok: bare z80 (default image under cpm -b, exit 42)\n");
		ran++;

		tr_join3(hello_bin, sizeof hello_bin, work, "/hello.bin", "");
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "-march=z80";
		av[ac++] = "-ffreestanding";
		av[ac++] = "-o";
		av[ac++] = hello_bin;
		av[ac++] = hello;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("hello z80 build");
		tr_join3(cpmout, sizeof cpmout, work, "/hello.out", "");
		av[0] = (char *)cpm;
		av[1] = "-b";
		av[2] = hello_bin;
		av[3] = NULL;
		tr_run_timeout(av, &rc, cpmout, 20);
		if(rc != 7)
			return fail("z80 hello (exit != 7)");
		if(tr_readfile(cpmout, log, sizeof log) < 0 || strncmp(log, "hi bare z80", 11) != 0)
			return fail("z80 hello output");
		printf("ok: bare z80 (console port + exit code)\n");
		ran++;

		tr_join3(z80_100, sizeof z80_100, work, "/z80_100.bin", "");
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "-march=z80";
		av[ac++] = "-ffreestanding";
		av[ac++] = "--org=0x100";
		av[ac++] = "-o";
		av[ac++] = z80_100;
		av[ac++] = mainl;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("z80 org 0x100 build");
		av[0] = (char *)cpm;
		av[1] = "-b0x100";
		av[2] = z80_100;
		av[3] = NULL;
		tr_run_timeout(av, &rc, "/dev/null", 20);
		if(rc != 42)
			return fail("z80 org 0x100 (exit != 42)");
		printf("ok: bare z80 (--org=0x100 under cpm -b0x100)\n");
		ran++;

		/* every processor of the Z80 family: its own <cpu>-bare
		 * product and runtime, run by the emulator as that cpu (the
		 * 8080 stops on any Z80 opcode, the Z180/eZ80 on the
		 * undocumented ones) */
		{
			static char *const zcpus[] = { "8080", "z180", "ez80", "r800", "z280" };
			char target[64], what[96];
			int z;

			for(z = 0; z < (int)(sizeof zcpus / sizeof zcpus[0]); z++) {
				snprintf(target, sizeof target, "--target=%s-bare", zcpus[z]);
				ac = 0;
				av[ac++] = (char *)alefc;
				av[ac++] = target;
				av[ac++] = "-o";
				av[ac++] = path;
				av[ac++] = mainl;
				av[ac++] = ex_z80;
				av[ac] = NULL;
				snprintf(what, sizeof what, "%s-bare build", zcpus[z]);
				if(tr_run(av, &rc, NULL) != 0 || rc != 0)
					return fail(what);
				av[0] = (char *)cpm; av[1] = "-m"; av[2] = zcpus[z];
				av[3] = "-b"; av[4] = path; av[5] = NULL;
				tr_run_timeout(av, &rc, "/dev/null", 20);
				snprintf(what, sizeof what, "%s-bare (exit != 42)", zcpus[z]);
				if(rc != 42)
					return fail(what);
				av[0] = (char *)alefc; av[1] = target; av[2] = "-o"; av[3] = hello_bin;
				av[4] = hello; av[5] = ex_z80; av[6] = NULL;
				snprintf(what, sizeof what, "%s-bare hello build", zcpus[z]);
				if(tr_run(av, &rc, NULL) != 0 || rc != 0)
					return fail(what);
				av[0] = (char *)cpm; av[1] = "-m"; av[2] = zcpus[z];
				av[3] = "-b"; av[4] = hello_bin; av[5] = NULL;
				tr_run_timeout(av, &rc, cpmout, 20);
				snprintf(what, sizeof what, "%s-bare hello (exit 7, console)", zcpus[z]);
				if(rc != 7 || tr_readfile(cpmout, log, sizeof log) < 0 ||
				   strncmp(log, "hi bare z80", 11) != 0)
					return fail(what);
				printf("ok: bare %s (%s-bare under cpm -m %s -b: exit 42, console + exit 7)\n",
					zcpus[z], zcpus[z], zcpus[z]);
				ran += 2;
			}
		}
	}else
		printf("SKIP: bare z80 run (CP/M emulator not found: %s)\n", cpm);

	tr_join3(path, sizeof path, work, "/layout.bin", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "--target=z80-bare";
	av[ac++] = "--script=machines/z80-romram.mem";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = layout_data;
	av[ac++] = ex_z80;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("romram build");
	sub[0] = "romram";
	sub[1] = path;
	sub[2] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("romram layout (.data not at 0x8000)");
	printf("ok: bare z80 (--script=z80-romram.mem places .data at 0x8000)\n");
	ran++;
	if(tr_on_path(cpm)){
		av[0] = (char *)cpm;
		av[1] = "-b";
		av[2] = path;
		av[3] = NULL;
		tr_run_timeout(av, &rc, "/dev/null", 20);
		if(rc != 42)
			return fail("romram run (exit != 42)");
		printf("ok: bare z80 (romram image under cpm -b, exit 42)\n");
		ran++;
	}

	{
		char crt0[TR_MaxPath], prog[TR_MaxPath];

		/* -nostartfiles: the program's own startup copies .data from its
		 * load image in ROM and clears .bss (LOAD ROM) */
		tr_join3(crt0, sizeof crt0, here, "/romload_crt0.S", "");
		tr_join3(prog, sizeof prog, here, "/romload.c", "");
		tr_join3(path, sizeof path, work, "/romload.bin", "");
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "--target=z80-bare";
		av[ac++] = "-nostartfiles";
		av[ac++] = "--script=machines/z80-romload.mem";
		av[ac++] = "-o";
		av[ac++] = path;
		av[ac++] = crt0;
		av[ac++] = prog;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("romload build");
		if(tr_on_path(cpm)){
			av[0] = (char *)cpm;
			av[1] = "-b";
			av[2] = path;
			av[3] = NULL;
			tr_run_timeout(av, &rc, "/dev/null", 20);
			if(rc != 134)
				return fail("romload run (exit != 134)");
			printf("ok: bare z80 (LOAD ROM: .data copied from ROM, -nostartfiles, exit 134)\n");
			ran++;
		}

		/* --defsym (as -Wl,): call handler / ld hl,(value+1) */
		{
			static const unsigned char want[6] = { 0xcd, 0x34, 0x12, 0x2a, 0x01, 0x80 };
			unsigned char got[8];
			char src[TR_MaxPath], out[TR_MaxPath];
			FILE *f;
			size_t n;

			tr_join3(src, sizeof src, here, "/defsym.s", "");
			tr_join3(out, sizeof out, work, "/defsym.bin", "");
			ac = 0;
			av[ac++] = (char *)alefc;
			av[ac++] = "--target=z80-bare";
			av[ac++] = "-nostartfiles";
			av[ac++] = "-Wl,--defsym=handler=0x1234,--defsym,value=0x8000";
			av[ac++] = "-o";
			av[ac++] = out;
			av[ac++] = src;
			av[ac] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				return fail("defsym build");
			f = fopen(out, "rb");
			if(f == NULL)
				return fail("defsym open");
			n = fread(got, 1, sizeof got, f);
			fclose(f);
			if(n != sizeof want || memcmp(got, want, sizeof want) != 0)
				return fail("defsym image (call 0x1234 / ld hl,(0x8001))");
			printf("ok: bare z80 (--defsym: absolute symbols)\n");
			ran++;
		}

		/* IMAGE, SEGMENT, RAW: a segment linked to run at 0x9000, at
		 * offset 0x100 of a 512-byte image, and raw bytes at 0x180 */
		{
			static const unsigned char wantmain[7] = { 0x21, 0x00, 0x90, 0xcd, 0x00, 0x90, 0x76 };
			static const unsigned char wantseg[5] = { 0x21, 0x04, 0x90, 0xc9, 0x5a };
			unsigned char img[0x200];
			char src[TR_MaxPath], mobj[TR_MaxPath], sobj[TR_MaxPath], out[TR_MaxPath];
			FILE *f;
			size_t n;

			tr_join3(mobj, sizeof mobj, work, "/main.o", "");
			tr_join3(sobj, sizeof sobj, work, "/seg.o", "");
			tr_join3(out, sizeof out, work, "/segment.bin", "");
			tr_join3(src, sizeof src, here, "/segment/main.s", "");
			av[0] = (char *)alefc; av[1] = "--target=z80-bare"; av[2] = "-c";
			av[3] = "-o"; av[4] = mobj; av[5] = src; av[6] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				return fail("segment main.s");
			tr_join3(src, sizeof src, here, "/segment/seg.s", "");
			av[4] = sobj; av[5] = src;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				return fail("segment seg.s");
			ac = 0;
			av[ac++] = (char *)alefc;
			av[ac++] = "--target=z80-bare";
			av[ac++] = "-nostartfiles";
			av[ac++] = "--script=tests/bare/segment/image.mem";
			av[ac++] = "-o";
			av[ac++] = out;
			av[ac++] = mobj;
			av[ac++] = sobj;
			av[ac] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				return fail("segment link");
			f = fopen(out, "rb");
			if(f == NULL)
				return fail("segment open");
			n = fread(img, 1, sizeof img, f);
			if(getc(f) != EOF)
				n++;
			fclose(f);
			if(n != sizeof img || memcmp(img, wantmain, sizeof wantmain) != 0 ||
			   img[0x10] != 0xff || memcmp(img + 0x100, wantseg, sizeof wantseg) != 0 ||
			   img[0x180] != 'R' || img[0x181] != 'A' || img[0x1ff] != 0xff)
				return fail("segment image (program, segment at 0x100 run at 0x9000, RAW at 0x180)");
			av[3] = "--script=tests/bare/segment/at.mem";
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				return fail("segment link (LOAD ROM AT)");
			f = fopen(out, "rb");
			if(f == NULL)
				return fail("segment open (LOAD ROM AT)");
			n = fread(img, 1, sizeof img, f);
			fclose(f);
			if(n != sizeof img || img[0] != 0xff || memcmp(img + 0x80, wantmain, sizeof wantmain) != 0 ||
			   memcmp(img + 0x100, wantseg, sizeof wantseg) != 0)
				return fail("segment image (LOAD ROM AT 0x80)");
			av[3] = "--script=tests/bare/segment/overlap.mem";
			if(tr_run_timeout(av, &rc, "/dev/null", 20) != 0 || rc == 0)
				return fail("segment: RAW over the program was not refused");
			printf("ok: bare z80 (IMAGE, SEGMENT run at another address, RAW, LOAD AT, overlap refused)\n");
			ran++;
		}

		/* FILL 0xFF: the same program padded to the whole 32K ROM */
		{
			char script[TR_MaxPath], fill_bin[TR_MaxPath];
			FILE *f;
			long sz;
			int last;

			if(!tr_join3(script, sizeof script, "--script=", here, "/romfill.mem"))
				return fail("romfill path");
			tr_join3(fill_bin, sizeof fill_bin, work, "/romfill.bin", "");
			ac = 0;
			av[ac++] = (char *)alefc;
			av[ac++] = "--target=z80-bare";
			av[ac++] = "-nostartfiles";
			av[ac++] = script;
			av[ac++] = "-o";
			av[ac++] = fill_bin;
			av[ac++] = crt0;
			av[ac++] = prog;
			av[ac] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				return fail("romfill build");
			f = fopen(fill_bin, "rb");
			if(f == NULL || fseek(f, -1, SEEK_END) != 0)
				return fail("romfill open");
			last = getc(f);
			sz = ftell(f);
			fclose(f);
			if(sz != 32768 || last != 0xFF)
				return fail("romfill image (not 32K padded with 0xFF)");
			if(tr_on_path(cpm)){
				av[0] = (char *)cpm;
				av[1] = "-b";
				av[2] = fill_bin;
				av[3] = NULL;
				tr_run_timeout(av, &rc, "/dev/null", 20);
				if(rc != 134)
					return fail("romfill run (exit != 134)");
			}
			printf("ok: bare z80 (LOAD ROM + FILL 0xFF: 32K image, exit 134)\n");
			ran++;
		}
		{
			char script[TR_MaxPath], low_bin[TR_MaxPath];
			unsigned char got[9];
			FILE *f;

			/* the variables below the code: ld sp,0x8000 (the RAM's
			 * top), ld hl,__data_end, ld de,__data_start = 0x4000 */
			if(!tr_join3(script, sizeof script, "--script=", here, "/ramlow.mem"))
				return fail("ramlow path");
			tr_join3(low_bin, sizeof low_bin, work, "/ramlow.bin", "");
			ac = 0;
			av[ac++] = (char *)alefc;
			av[ac++] = "--target=z80-bare";
			av[ac++] = "-nostartfiles";
			av[ac++] = script;
			av[ac++] = "-o";
			av[ac++] = low_bin;
			av[ac++] = crt0;
			av[ac++] = prog;
			av[ac] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0)
				return fail("ramlow build");
			f = fopen(low_bin, "rb");
			if(f == NULL || fread(got, 1, sizeof got, f) != sizeof got)
				return fail("ramlow open");
			fclose(f);
			if(got[0] != 0x31 || got[1] != 0x00 || got[2] != 0x80 ||
			   got[6] != 0x11 || got[7] != 0x00 || got[8] != 0x40)
				return fail("ramlow image (.data not at 0x4000)");

			/* a data region starting inside the code is refused */
			if(!tr_join3(script, sizeof script, "--script=", here, "/ramoverlap.mem"))
				return fail("ramoverlap path");
			av[3] = script;
			if(tr_run(av, &rc, "/dev/null") != 0 || rc == 0)
				return fail("ramoverlap (linked)");
			printf("ok: bare z80 (LOAD ROM, .data/.bss below the code; overlap refused)\n");
			ran++;
		}
	}

	{
		char flat_bin[TR_MaxPath], def_bin[TR_MaxPath];

		tr_join3(flat_bin, sizeof flat_bin, work, "/flat.bin", "");
		tr_join3(def_bin, sizeof def_bin, work, "/def.bin", "");
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "--target=z80-bare";
		av[ac++] = "--script=machines/z80-flat.mem";
		av[ac++] = "-o";
		av[ac++] = flat_bin;
		av[ac++] = mainl;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("flat mem");
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "--target=z80-bare";
		av[ac++] = "-o";
		av[ac++] = def_bin;
		av[ac++] = mainl;
		av[ac++] = ex_z80;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0)
			return fail("def bin");
		sub[0] = "prefix";
		sub[1] = flat_bin;
		sub[2] = def_bin;
		sub[3] = "6";
		sub[4] = NULL;
		if(run_check(check, &rc, sub) != 0 || rc != 0)
			return fail("z80-flat.mem entry differs from default --org=0");
		printf("ok: bare z80 (--script=z80-flat.mem ≡ default org 0 entry)\n");
		ran++;
	}

	tr_join3(path, sizeof path, work, "/board.bin", "");
	ac = 0;
	av[ac++] = (char *)alefc;
	av[ac++] = "--board=z80-romram";
	av[ac++] = "-o";
	av[ac++] = path;
	av[ac++] = layout_data;
	av[ac++] = ex_z80;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return fail("board build");
	sub[0] = "romram";
	sub[1] = path;
	sub[2] = NULL;
	if(run_check(check, &rc, sub) != 0 || rc != 0)
		return fail("--board=z80-romram layout");
	{
		char layout_bin[TR_MaxPath];
		tr_join3(layout_bin, sizeof layout_bin, work, "/layout.bin", "");
		sub[0] = "same";
		sub[1] = path;
		sub[2] = layout_bin;
		sub[3] = NULL;
		if(run_check(check, &rc, sub) != 0 || rc != 0)
			return fail("--board=z80-romram differs from --target+--script");
	}
	printf("ok: bare z80 (--board=z80-romram ≡ target+script)\n");
	ran++;

	tr_rmtree(work);
	printf("%d bare-metal checks passed\n", ran);
	return status;
}
