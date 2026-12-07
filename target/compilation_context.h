#ifndef ALEF_COMPILATION_CONTEXT_H
#define ALEF_COMPILATION_CONTEXT_H

#include "target.h"

/*
 * State owned by one compiler invocation.  This object is passed explicitly;
 * it must never be replaced by a process-wide "current compilation" global.
 * The frontend consults only target_info; target, backend and codegen are
 * for code generation.  Compilation options join this structure only when
 * their contracts are introduced and their existing globals can be removed.
 */
typedef struct CompilationContext CompilationContext;
typedef struct CodegenOptions CodegenOptions;
typedef struct Backend Backend;		/* alef-cc/backend.h */

/* What the native backend is asked to produce, beyond the Target. */
struct CodegenOptions {
	int object;		/* relocatable output (object or assembly text):
				 * every address is symbolic */
	int pic;		/* -f pic|PIC|pie|PIE: 0 none, 1 small, 2 large */
	int pie;		/* -f pie|PIE: the pic level of an executable, else 0 */
	int visibility;		/* -f visibility=: default visibility of the symbols
				 * this unit defines (0 default, 1 hidden, 2 protected) */
	int staticlibc;		/* linked against Alef's own libc, not the host's */
	int stackset;		/* -f stack=ADDR given */
	long stacktop;		/* the initial stack pointer then */
	int debuginfo;		/* line tables (-g0 clears it) */
	unsigned sanitize;	/* -f sanitize=: the UBSan checks (Sanitize*) */
	unsigned sanitizerecover;	/* of those, the ones that continue after
				 * reporting; the others stop the program */
	const char *source;	/* the source file, for debug information */
	const char *cpu;	/* -f cpu=: a .CPU of the target's ISA table;
				 * nil = the table's default */
	int csource;		/* the unit is C, not Alef: C's exit() and the
				 * return from main() mean what C says */
	int speed;		/* -O1/-O2/-O3: speed over size (the Z80 family:
				 * no code outlined into shared routines) */
	int nostartfiles;	/* -nostartfiles: no entry code is emitted, and
				 * main() is an ordinary function that returns to
				 * the startup code the program brings */
};

/*
 * -fsanitize= checks of the undefined-behavior sanitizer: each failing
 * check calls the __ubsan_handle_* entry of the common UBSan ABI.
 */
enum {
	SanitizeSignedOverflow	= 1<<0,	/* signed-integer-overflow */
	SanitizeDivZero		= 1<<1,	/* integer-divide-by-zero */
	SanitizeShiftExponent	= 1<<2,	/* shift-exponent */
	SanitizeShiftBase	= 1<<3,	/* shift-base */
	SanitizeNull		= 1<<4,	/* null */
	SanitizeVlaBound	= 1<<5,	/* vla-bound */
	SanitizeAlignment	= 1<<6,	/* alignment */
	SanitizeBool		= 1<<7,	/* bool */
	SanitizeBounds		= 1<<8,	/* bounds */
	SanitizeFloatCast	= 1<<9,	/* float-cast-overflow */
	SanitizePointerOverflow	= 1<<10,	/* pointer-overflow */
	SanitizeUnreachable	= 1<<11,	/* unreachable */
	SanitizeBuiltin		= 1<<12,	/* builtin */
	SanitizeEnum		= 1<<13,	/* enum: nothing to check in C */
	SanitizeUndefined	= (1<<14) - 1
};

struct CompilationContext {
	const Target *target;		/* code generation: Arch + ABI + Platform */
	const TargetInfo *target_info;	/* semantics: the ABI's data model */
	const Backend *backend;		/* native code generator; nil = C99 */
	CodegenOptions codegen;
};

#endif
