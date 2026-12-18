#ifndef ALEF_TARGET_H
#define ALEF_TARGET_H

#include "target_info.h"

/*
 * A resolved compilation target: Arch + ABI/DataModel + Platform.  Target
 * resolution is the only place that interprets user spellings (product
 * names, triple OS fields, -march values); everything downstream consults
 * these immutable descriptors and their named capabilities.
 *
 * Arch identifies the ISA only; its `name` is the .tab/assembler spelling.
 * The ABI selects the C/Alef data model, so two ABIs of one Arch may expose
 * different TargetInfo.  Platform describes the environment the generated
 * program runs in.
 */
/*
 * Every processor with its own isa/tables/<name>.tab is an Arch, with its
 * own backend. The Z80 family members (8080, Z80, Z180, eZ80, R800, Z280)
 * share the object format, the ABI and the platforms: `family` names it.
 */
typedef enum TargetArchId {
	TARGET_ARCH_X86_64,
	TARGET_ARCH_RISCV64,
	TARGET_ARCH_Z80,
	TARGET_ARCH_I8080,
	TARGET_ARCH_Z180,
	TARGET_ARCH_EZ80,
	TARGET_ARCH_R800,
	TARGET_ARCH_Z280
} TargetArchId;

typedef enum TargetAbiId {
	TARGET_ABI_SYSV_X86_64,
	TARGET_ABI_RISCV_LP64,
	TARGET_ABI_ALEF_Z80
} TargetAbiId;

typedef enum TargetPlatformId {
	TARGET_PLATFORM_LINUX,
	TARGET_PLATFORM_CPM,
	TARGET_PLATFORM_BARE,
	TARGET_PLATFORM_ELF	/* freestanding ELF, e.g. riscv64-unknown-elf */
} TargetPlatformId;

typedef struct TargetArch TargetArch;
typedef struct TargetAbi TargetAbi;
typedef struct TargetPlatform TargetPlatform;
typedef struct TargetCapabilities TargetCapabilities;
typedef struct Target Target;
typedef struct TargetProduct TargetProduct;

struct TargetArch {
	TargetArchId id;
	const char *name;	/* ISA spelling: .tab, alef-as, alef-ld -march= */
	const char *label;	/* public spelling used by product names */
	TargetArchId family;	/* the Arch whose ABI and platforms it shares */
	/* the host cpp's -march spelling of the ISA level this Arch's
	 * assembler encodes, so cpp predefines its macros (__SSE2__, no
	 * __FMA__ ...) and not those of the host compiler's default; 0 when
	 * the host cpp has no such Arch */
	const char *cpp_march;
};

struct TargetAbi {
	TargetAbiId id;
	const char *name;
	TargetArchId arch;	/* the family it is defined for */
	AlefDataModel data_model;
};

struct TargetPlatform {
	TargetPlatformId id;
	const char *name;
	const char *runtime;	/* runtime family, for target descriptions */
};

struct TargetCapabilities {
	unsigned concurrency_runtime;	/* libalef: par, alt, channels, procs */
	unsigned elf;			/* default image is ELF */
	unsigned raw_binary;		/* default image is a raw binary */
	unsigned hosted;		/* an OS/runtime is assumed */
	unsigned freestanding;		/* no OS or runtime is assumed */
	unsigned position_independent;	/* -fPIC/-fPIE have a meaning */
	unsigned dynamic_link;		/* a dynamic loader exists */
	unsigned default_pie;		/* hosted links are PIE by default */
};

struct Target {
	const char *name;
	const TargetArch *arch;
	const TargetAbi *abi;
	const TargetPlatform *platform;
	TargetCapabilities caps;
	const char *org;	/* default image origin; 0 = linker default */
	/* Archives the driver links from the target's own sysroot:
	 * libc unless -nostdlib; support always.  0 = none. */
	const char *sysroot_libc;
	const char *sysroot_support;
	/* the portable concurrency runtime (runtime/alef) on targets whose
	 * Alef proc/task/chan/alt/par are coroutines; 0 = none or hosted */
	const char *sysroot_alef;
	/* the C library (alef/libc) where the platform has no other:
	 * the C99 library over the runtime's console and allocator */
	const char *sysroot_c;
};

/* Named, user-facing selection of a Target.  Aliases are not primary. */
struct TargetProduct {
	const char *name;
	const Target *target;
	int primary;
};

const TargetArch *target_arch_find(const char *name);
const TargetPlatform *target_platform_find(const char *os);
const Target *target_find(const char *name);
const TargetInfo *target_data_model(const Target *t);

/*
 * Resolve a target from an architecture spelling, an optional OS spelling
 * and a freestanding request.  A missing Arch is x86_64; a missing OS is
 * the Arch's hosted platform.  A freestanding request turns a hosted
 * platform into its freestanding counterpart.  Returns 0 for spellings or
 * combinations that name no target.
 */
const Target *target_resolve(const char *arch, const char *os, int freestanding);

/*
 * What the toolchain knows about the code generator of an Arch without
 * linking it: the driver plans the pipeline from this, and alef-cc checks
 * its registered Backend implementations against it.
 */
typedef struct BackendInfo BackendInfo;

struct BackendInfo {
	TargetArchId arch;
	const char *name;
	unsigned direct_object;	/* writes Obj6 objects; else assembly for alef-as */
};

const BackendInfo *backend_info(TargetArchId arch);

int target_nproducts(void);
const TargetProduct *target_product(int i);
const TargetProduct *target_product_find(const char *name);

#endif
