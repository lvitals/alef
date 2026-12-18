#include "target.h"

#include <string.h>

#define ZARCH(id, name)	[TARGET_ARCH_##id] = { TARGET_ARCH_##id, name, name, TARGET_ARCH_Z80, 0 }

static const TargetArch arches[] = {
	/* isa/tables/x86_64.tab: baseline x86-64 (SSE2) */
	[TARGET_ARCH_X86_64] = { TARGET_ARCH_X86_64, "x86_64", "amd64", TARGET_ARCH_X86_64, "x86-64" },
	[TARGET_ARCH_RISCV64] = { TARGET_ARCH_RISCV64, "riscv64", "riscv64", TARGET_ARCH_RISCV64, 0 },
	/* the Z80 family, in the order the processors descend from each other */
	ZARCH(I8080, "8080"),
	ZARCH(Z80, "z80"),
	ZARCH(Z180, "z180"),
	ZARCH(EZ80, "ez80"),
	ZARCH(R800, "r800"),
	ZARCH(Z280, "z280")
};

static const TargetAbi abis[] = {
	[TARGET_ABI_SYSV_X86_64] = {
		TARGET_ABI_SYSV_X86_64, "sysv-x86_64", TARGET_ARCH_X86_64, ALEF_DM_LP64
	},
	[TARGET_ABI_RISCV_LP64] = {
		TARGET_ABI_RISCV_LP64, "lp64", TARGET_ARCH_RISCV64, ALEF_DM_LP64
	},
	[TARGET_ABI_ALEF_Z80] = {
		TARGET_ABI_ALEF_Z80, "alef-z80", TARGET_ARCH_Z80, ALEF_DM_Z80
	}
};

static const TargetPlatform platforms[] = {
	[TARGET_PLATFORM_LINUX] = { TARGET_PLATFORM_LINUX, "linux", "posix" },
	[TARGET_PLATFORM_CPM] = { TARGET_PLATFORM_CPM, "cpm", "cpm" },
	[TARGET_PLATFORM_BARE] = { TARGET_PLATFORM_BARE, "bare", "freestanding" },
	[TARGET_PLATFORM_ELF] = { TARGET_PLATFORM_ELF, "elf", "freestanding" }
};

#define ARCH(a)		(&arches[TARGET_ARCH_##a])
#define ABI(a)		(&abis[TARGET_ABI_##a])
#define PLATFORM(p)	(&platforms[TARGET_PLATFORM_##p])

/*
 * Capability columns: concurrency_runtime, elf, raw_binary, hosted,
 * freestanding, position_independent, dynamic_link, default_pie.
 * The concurrency runtime is libalef: the POSIX one (threads) on hosted
 * amd64, the portable one (coroutines, runtime/alef) on RISC-V and the
 * Z80 family.
 */
enum {
	AMD64_LINUX, AMD64_BARE, AMD64_ELF,
	RISCV64_LINUX, RISCV64_BARE, RISCV64_ELF,
	I8080_CPM, I8080_BARE, Z80_CPM, Z80_BARE, Z180_CPM, Z180_BARE,
	EZ80_CPM, EZ80_BARE, R800_CPM, R800_BARE, Z280_CPM, Z280_BARE
};

static const Target targets[] = {
	[AMD64_LINUX] = { "amd64-linux", ARCH(X86_64), ABI(SYSV_X86_64), PLATFORM(LINUX),
	  { 1, 1, 0, 1, 0, 1, 1, 1 }, 0, 0, 0, 0, 0 },
	[AMD64_BARE] = { "amd64-bare", ARCH(X86_64), ABI(SYSV_X86_64), PLATFORM(BARE),
	  { 0, 0, 1, 0, 1, 1, 0, 0 }, 0, 0, 0, 0, 0 },
	[AMD64_ELF] = { "amd64-elf", ARCH(X86_64), ABI(SYSV_X86_64), PLATFORM(ELF),
	  { 0, 1, 0, 0, 1, 1, 0, 0 }, 0, 0, 0, 0, 0 },
	/* RISC-V: Alef concurrency through the portable runtime's coroutines.
	 * No dynamic linking yet (alef-ld has no RISC-V PLT/GOT), so hosted
	 * links are static: dynamic_link = 0 makes the driver say so. */
	[RISCV64_LINUX] = { "riscv64-linux", ARCH(RISCV64), ABI(RISCV_LP64), PLATFORM(LINUX),
	  { 1, 1, 0, 1, 0, 1, 0, 0 }, 0, 0, 0, "libalef-riscv64.a", 0 },
	[RISCV64_BARE] = { "riscv64-bare", ARCH(RISCV64), ABI(RISCV_LP64), PLATFORM(BARE),
	  { 1, 0, 1, 0, 1, 1, 0, 0 }, 0, 0, 0, "libalef-riscv64-bare.a", 0 },
	[RISCV64_ELF] = { "riscv64-elf", ARCH(RISCV64), ABI(RISCV_LP64), PLATFORM(ELF),
	  { 0, 1, 0, 0, 1, 1, 0, 0 }, 0, 0, 0, 0, 0 },
	/* Z80 family, one pair per processor: CP/M programs load at the
	 * TPA; bare images start at the reset vector. Both link the
	 * processor's own rtsoft (software arithmetic), the C library
	 * (libc-<cpu>) and, on CP/M, the console runtime (libcpm-<cpu>).
	 * Alef concurrency runs as coroutines (libalef-<cpu>). */
#define ZCPM(id, name) \
	[id##_CPM] = { name "-cpm", ARCH(id), ABI(ALEF_Z80), PLATFORM(CPM), \
	  { 1, 0, 1, 1, 0, 0, 0, 0 }, "0x100", "libcpm-" name ".a", "rtsoft-" name ".a", \
	  "libalef-" name ".a", "libc-" name ".a" }, \
	[id##_BARE] = { name "-bare", ARCH(id), ABI(ALEF_Z80), PLATFORM(BARE), \
	  { 1, 0, 1, 0, 1, 0, 0, 0 }, "0", 0, "rtsoft-" name ".a", "libalef-" name "-bare.a", \
	  "libc-" name "-bare.a" }
	ZCPM(I8080, "8080"),
	ZCPM(Z80, "z80"),
	ZCPM(Z180, "z180"),
	ZCPM(EZ80, "ez80"),
	ZCPM(R800, "r800"),
	ZCPM(Z280, "z280")
#undef ZCPM
};

#define TARGET(t)	(&targets[t])

static const TargetProduct products[] = {
	{ "8080-bare", TARGET(I8080_BARE), 1 },
	{ "8080-cpm", TARGET(I8080_CPM), 1 },
	{ "z80-bare", TARGET(Z80_BARE), 1 },
	{ "z80-cpm", TARGET(Z80_CPM), 1 },
	{ "z180-bare", TARGET(Z180_BARE), 1 },
	{ "z180-cpm", TARGET(Z180_CPM), 1 },
	{ "ez80-bare", TARGET(EZ80_BARE), 1 },
	{ "ez80-cpm", TARGET(EZ80_CPM), 1 },
	{ "r800-bare", TARGET(R800_BARE), 1 },
	{ "r800-cpm", TARGET(R800_CPM), 1 },
	{ "z280-bare", TARGET(Z280_BARE), 1 },
	{ "z280-cpm", TARGET(Z280_CPM), 1 },
	{ "amd64-bare", TARGET(AMD64_BARE), 1 },
	{ "x86_64-bare", TARGET(AMD64_BARE), 0 },
	{ "amd64-linux", TARGET(AMD64_LINUX), 1 },
	{ "x86_64-linux", TARGET(AMD64_LINUX), 0 },
	{ "riscv64-bare", TARGET(RISCV64_BARE), 1 },
	{ "riscv64-linux", TARGET(RISCV64_LINUX), 1 }
};

#define NELEM(a)	((int)(sizeof (a) / sizeof (a)[0]))

/* amd64 encodes its own objects; the others print text for alef-as.
 * Every processor of the Z80 family has its own backend (backend/<cpu>/),
 * built on its parent's like its .tab. */
static const BackendInfo backend_infos[] = {
	[TARGET_ARCH_X86_64] = { TARGET_ARCH_X86_64, "amd64", 1 },
	[TARGET_ARCH_RISCV64] = { TARGET_ARCH_RISCV64, "riscv64", 0 },
	[TARGET_ARCH_I8080] = { TARGET_ARCH_I8080, "8080", 0 },
	[TARGET_ARCH_Z80] = { TARGET_ARCH_Z80, "z80", 0 },
	[TARGET_ARCH_Z180] = { TARGET_ARCH_Z180, "z180", 0 },
	[TARGET_ARCH_EZ80] = { TARGET_ARCH_EZ80, "ez80", 0 },
	[TARGET_ARCH_R800] = { TARGET_ARCH_R800, "r800", 0 },
	[TARGET_ARCH_Z280] = { TARGET_ARCH_Z280, "z280", 0 }
};

const BackendInfo *
backend_info(TargetArchId arch)
{
	if((int)arch < 0 || (int)arch >= NELEM(backend_infos))
		return 0;
	return &backend_infos[arch];
}

const TargetArch *
target_arch_find(const char *name)
{
	int i;

	if(name == 0)
		return 0;
	for(i = 0; i < NELEM(arches); i++)
		if(strcmp(name, arches[i].name) == 0 || strcmp(name, arches[i].label) == 0)
			return &arches[i];
	return 0;
}

const TargetPlatform *
target_platform_find(const char *os)
{
	if(os == 0)
		return 0;
	if(strcmp(os, "linux") == 0 || strcmp(os, "gnu") == 0)
		return PLATFORM(LINUX);
	if(strcmp(os, "cpm") == 0)
		return PLATFORM(CPM);
	if(strcmp(os, "bare") == 0 || strcmp(os, "none") == 0)
		return PLATFORM(BARE);
	if(strcmp(os, "elf") == 0)
		return PLATFORM(ELF);
	return 0;
}

const Target *
target_find(const char *name)
{
	int i;

	if(name == 0)
		return 0;
	for(i = 0; i < NELEM(targets); i++)
		if(strcmp(name, targets[i].name) == 0)
			return &targets[i];
	return 0;
}

const TargetInfo *
target_data_model(const Target *t)
{
	if(t == 0)
		return 0;
	return target_info(t->abi->data_model);
}

static const Target *
select_target(const TargetArch *arch, const TargetPlatform *platform)
{
	int i;

	for(i = 0; i < NELEM(targets); i++)
		if(targets[i].arch == arch && targets[i].platform == platform)
			return &targets[i];
	return 0;
}

const Target *
target_resolve(const char *archname, const char *os, int freestanding)
{
	const TargetArch *arch;
	const TargetPlatform *platform;
	const Target *t;

	arch = archname != 0 ? target_arch_find(archname) : ARCH(X86_64);
	if(arch == 0)
		return 0;
	if(os != 0)
		platform = target_platform_find(os);
	else if(arch->family == TARGET_ARCH_Z80)
		platform = PLATFORM(CPM);
	else
		platform = PLATFORM(LINUX);
	if(platform == 0)
		return 0;
	if(freestanding && platform->id == TARGET_PLATFORM_LINUX)
		platform = PLATFORM(ELF);
	else if(freestanding && platform->id == TARGET_PLATFORM_CPM)
		platform = PLATFORM(BARE);
	t = select_target(arch, platform);
	/* An Arch without freestanding ELF images (the Z80 family) runs bare instead. */
	if(t == 0 && platform->id == TARGET_PLATFORM_ELF)
		t = select_target(arch, PLATFORM(BARE));
	return t;
}

int
target_nproducts(void)
{
	return NELEM(products);
}

const TargetProduct *
target_product(int i)
{
	if(i < 0 || i >= NELEM(products))
		return 0;
	return &products[i];
}

const TargetProduct *
target_product_find(const char *name)
{
	int i;

	if(name == 0)
		return 0;
	for(i = 0; i < NELEM(products); i++)
		if(strcmp(name, products[i].name) == 0)
			return &products[i];
	return 0;
}
