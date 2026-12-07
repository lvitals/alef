#include <stdio.h>
#include <string.h>

#include "../../target/target.h"

static int checks;
static int failures;

static void
check(int condition, const char *message)
{
	checks++;
	if(!condition) {
		fprintf(stderr, "FAIL: %s\n", message);
		failures++;
	}
}

static int
named(const Target *t, const char *name)
{
	return t != NULL && strcmp(t->name, name) == 0;
}

/* The product matrix preserved by phase 0, now as resolved descriptors. */
static void
check_product(const char *name, const char *target, const char *arch,
	const char *platform, AlefDataModel model, int hosted, int raw)
{
	const TargetProduct *p;
	const Target *t;
	char message[128];

	snprintf(message, sizeof message, "product %s", name);
	p = target_product_find(name);
	check(p != NULL, message);
	if(p == NULL)
		return;
	t = p->target;
	check(named(t, target), message);
	check(strcmp(t->arch->name, arch) == 0, message);
	check(strcmp(t->platform->name, platform) == 0, message);
	check(t->abi->arch == t->arch->family, message);
	check(t->abi->data_model == model, message);
	check(target_data_model(t) == target_info(model), message);
	check(t->caps.hosted == (unsigned)hosted, message);
	check(t->caps.freestanding == (unsigned)!hosted, message);
	check(t->caps.raw_binary == (unsigned)raw, message);
	check(t->caps.elf == (unsigned)!raw, message);
	check(target_find(t->name) == t, message);
}

int
main(void)
{
	const Target *t;
	int i, primary;

	check_product("amd64-linux", "amd64-linux", "x86_64", "linux", ALEF_DM_LP64, 1, 0);
	check_product("x86_64-linux", "amd64-linux", "x86_64", "linux", ALEF_DM_LP64, 1, 0);
	check_product("amd64-bare", "amd64-bare", "x86_64", "bare", ALEF_DM_LP64, 0, 1);
	check_product("x86_64-bare", "amd64-bare", "x86_64", "bare", ALEF_DM_LP64, 0, 1);
	check_product("riscv64-linux", "riscv64-linux", "riscv64", "linux", ALEF_DM_LP64, 1, 0);
	check_product("riscv64-bare", "riscv64-bare", "riscv64", "bare", ALEF_DM_LP64, 0, 1);
	check_product("z80-cpm", "z80-cpm", "z80", "cpm", ALEF_DM_Z80, 1, 1);
	check_product("z80-bare", "z80-bare", "z80", "bare", ALEF_DM_Z80, 0, 1);
	/* every processor of the Z80 family is its own Arch and products */
	{
		static const char *const zcpus[] = { "8080", "z180", "ez80", "r800", "z280" };
		char cpm[32], bare[32];

		for(i = 0; i < (int)(sizeof zcpus / sizeof zcpus[0]); i++) {
			snprintf(cpm, sizeof cpm, "%s-cpm", zcpus[i]);
			snprintf(bare, sizeof bare, "%s-bare", zcpus[i]);
			check_product(cpm, cpm, zcpus[i], "cpm", ALEF_DM_Z80, 1, 1);
			check_product(bare, bare, zcpus[i], "bare", ALEF_DM_Z80, 0, 1);
			check(named(target_resolve(zcpus[i], NULL, 0), cpm), "z80 family default platform");
			check(named(target_resolve(zcpus[i], NULL, 1), bare), "z80 family freestanding");
			check(target_arch_find(zcpus[i])->family == TARGET_ARCH_Z80, "z80 family");
			check(backend_info(target_arch_find(zcpus[i])->id)->arch == target_arch_find(zcpus[i])->id,
				"every z80 family processor has its own backend");
		}
		check(target_find("z80-cpm")->arch != target_find("ez80-cpm")->arch, "ez80 is not z80");
	}
	check(target_product_find("bogus") == NULL, "unknown product is rejected");

	primary = 0;
	for(i = 0; i < target_nproducts(); i++)
		primary += target_product(i)->primary;
	check(primary == 16, "sixteen primary products (amd64 and riscv64 linux/bare, six Z80-family cpus x cpm/bare)");
	check(target_product(target_nproducts()) == NULL, "product index is bounded");

	check(target_arch_find("amd64") == target_arch_find("x86_64"), "amd64 is an Arch alias");
	check(target_arch_find("native") == NULL, "tuning names are not Arches");

	check(named(target_resolve(NULL, NULL, 0), "amd64-linux"), "default target");
	check(named(target_resolve("riscv64", NULL, 0), "riscv64-linux"), "riscv64 default platform");
	check(named(target_resolve("z80", NULL, 0), "z80-cpm"), "z80 default platform");
	check(named(target_resolve("x86_64", "gnu", 0), "amd64-linux"), "gnu is Linux");
	check(named(target_resolve("z80", "none", 0), "z80-bare"), "none is bare");
	check(named(target_resolve("riscv64", "elf", 0), "riscv64-elf"), "freestanding ELF");
	check(named(target_resolve("z80", "elf", 0), "z80-bare"), "z80 has no ELF images");
	check(named(target_resolve("x86_64", "linux", 1), "amd64-elf"), "-ffreestanding on Linux");
	check(named(target_resolve("z80", "cpm", 1), "z80-bare"), "-ffreestanding on CP/M");
	check(named(target_resolve("z80", "bare", 1), "z80-bare"), "bare stays bare");
	check(target_resolve("x86_64", "cpm", 0) == NULL, "x86_64 has no CP/M target");
	check(target_resolve("z80", "linux", 0) == NULL, "z80 has no Linux target");
	check(target_resolve("x86_64", "freebsd", 0) == NULL, "unknown OS is rejected");
	check(target_resolve("sparc", NULL, 0) == NULL, "unknown Arch is rejected");

	t = target_find("amd64-linux");
	check(t->caps.concurrency_runtime, "libalef is available on hosted amd64");
	check(t->caps.default_pie && t->caps.dynamic_link, "hosted amd64 is PIE and dynamic");
	t = target_find("riscv64-linux");
	check(t->caps.concurrency_runtime && t->sysroot_alef != NULL &&
	    strcmp(t->sysroot_alef, "libalef-riscv64.a") == 0, "riscv64 links the portable libalef");
	check(!t->caps.default_pie, "riscv64 is not PIE by default");
	check(!t->caps.dynamic_link, "riscv64 has no dynamic linking: hosted links are static");
	t = target_find("riscv64-bare");
	check(t->caps.concurrency_runtime && t->sysroot_alef != NULL &&
	    strcmp(t->sysroot_alef, "libalef-riscv64-bare.a") == 0, "bare riscv64 links its own libalef");
	t = target_find("riscv64-elf");
	check(!t->caps.concurrency_runtime && t->sysroot_alef == NULL, "freestanding riscv64 ELF has no runtime");
	t = target_find("amd64-bare");
	check(!t->caps.concurrency_runtime && !t->caps.dynamic_link, "bare has no runtime");
	t = target_find("z80-cpm");
	check(!t->caps.position_independent, "z80 has no position-independent code");
	check(t->org != NULL && strcmp(t->org, "0x100") == 0, "CP/M loads at the TPA");
	t = target_find("z80-bare");
	check(t->org != NULL && strcmp(t->org, "0") == 0, "bare z80 starts at reset");
	check(target_find("amd64-bare")->org == NULL, "amd64 bare uses linker default org");
	t = target_find("z80-cpm");
	check(t->sysroot_libc != NULL && strcmp(t->sysroot_libc, "libcpm-z80.a") == 0,
		"CP/M links its libc");
	check(t->sysroot_support != NULL && strcmp(t->sysroot_support, "rtsoft-z80.a") == 0,
		"CP/M links rtsoft");
	t = target_find("z80-bare");
	check(t->sysroot_libc == NULL && t->sysroot_support != NULL,
		"bare z80 links rtsoft only");
	check(target_find("amd64-linux")->sysroot_support == NULL,
		"hosted amd64 has no sysroot support archive");

	check(backend_info(TARGET_ARCH_X86_64)->direct_object, "amd64 writes objects");
	check(!backend_info(TARGET_ARCH_RISCV64)->direct_object, "riscv64 prints assembly");
	check(!backend_info(TARGET_ARCH_Z80)->direct_object, "z80 prints assembly");
	for(i = 0; i < target_nproducts(); i++)
		check(backend_info(target_product(i)->target->arch->id)->arch ==
			target_product(i)->target->arch->id, "every product Arch has a backend");
	check(backend_info((TargetArchId)99) == NULL, "unknown Arch has no backend");

	printf("test_target: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
