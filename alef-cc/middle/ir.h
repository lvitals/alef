#ifndef ALEF_MIDDLE_IR_H
#define ALEF_MIDDLE_IR_H

/*
 * Alef IR: the contract between lowering (middle) and the backends.
 *
 * It is deliberately small and not SSA.  A module owns globals and
 * functions; a function owns typed temporaries, stack slots and basic
 * blocks; a block owns its instructions.  Temporaries may be assigned more
 * than once (values that meet at a join go through a temporary or a slot).
 *
 * Nothing here names a register, an ISA opcode or an ABI: integer and
 * pointer widths are types, pointer size is the backend's (TargetInfo), and
 * each backend lowers CALL/RETURN through its own calling convention.  This
 * header depends on no frontend (Node/Type/Sym) or backend declaration.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum IrType {
	IR_VOID,
	IR_I8,
	IR_I16,
	IR_I32,
	IR_I64,
	IR_F32,
	IR_F64,
	IR_PTR,		/* width belongs to the target's data model */
	IR_FX		/* C long double wider than double: the target's
			 * extended format (size from its data model) */
} IrType;

typedef enum IrOp {
	IR_CONST,	/* dst = imm / fimm */
	IR_ADDRESS,	/* dst:ptr = &global | &slot | &function; with a, the
			 * slot of `slotowner` in the frame a (FRAME there) */
	IR_LOAD,	/* dst = *a */
	IR_STORE,	/* *a = b */
	IR_ADD,		/* dst = a op b; ADD/SUB also ptr = ptr op int (bytes) */
	IR_SUB,
	IR_MUL,
	IR_DIV,
	IR_MOD,
	IR_AND,
	IR_OR,
	IR_XOR,
	IR_SHL,
	IR_SHR,
	IR_CMP,		/* dst:int = a pred b */
	IR_CAST,	/* dst = (type)a; same type: copy */
	IR_BRANCH,	/* if a != 0 goto target[0] else goto target[1] */
	IR_JUMP,	/* goto target[0] */
	IR_CALL,	/* [dst =] callee(args) or [dst =] (*a)(args) */
	IR_RETURN,	/* return [a] */
	IR_SWITCH,	/* goto the case whose value equals a, else target[0] */
	IR_COPY,	/* copy agg->size bytes from *b to *a */
	/*
	 * Variable arguments.  `a` is the address of a va_list object, whose
	 * size and layout belong to the target (the C type va_list says how
	 * much storage it takes).  VASTART only in a variadic function.
	 */
	IR_VASTART,	/* start *a after the named parameters */
	IR_VAARG,	/* dst = next argument of the result type from *a;
			 * with agg: the next aggregate, stored through b */
	IR_VAEND,	/* end *a */
	IR_VACOPY,	/* *a = copy of *b */
	IR_NEG,		/* dst = -a (floats: the sign flips, -0.0 included) */
	IR_ASM,		/* inline assembly: asmx */
	IR_ALLOCA,	/* dst:ptr = a bytes of this call's stack, maximally
			 * aligned, released when the function returns */
	IR_FRAME,	/* dst:ptr = this function's frame: the value through
			 * which a function sharing it (frameof) reaches its
			 * slots - see ADDRESS */
	IR_NOPS
} IrOp;

/* Signedness of operations whose meaning depends on it (DIV, MOD, SHR,
 * ordered CMP) and, for CAST, of its integer side: the source of an
 * integer widening or int->float, the result of float->int. */
typedef enum IrSign {
	IR_UNSIGNED,
	IR_SIGNED
} IrSign;

typedef enum IrPred {
	IR_EQ,
	IR_NE,
	IR_LT,
	IR_LE,
	IR_GT,
	IR_GE
} IrPred;

/*
 * Linkage of a global is a property of the symbol in the compilation
 * unit: a declaration (not `defined`) of data another module of the same
 * unit defines keeps its local or export linkage; only data no module of
 * the unit defines is extern.  A function without blocks is always an
 * extern declaration.
 */
typedef enum IrLinkage {
	IR_LOCAL,	/* this unit's, not visible to other units */
	IR_EXPORT,	/* this unit's, visible to other units */
	IR_EXTERN	/* defined in another unit */
} IrLinkage;

typedef enum IrVisibility {
	IR_VISIBILITY_DEFAULT,
	IR_VISIBILITY_HIDDEN,
	IR_VISIBILITY_PROTECTED
} IrVisibility;

typedef struct IrModule IrModule;
typedef struct IrGlobal IrGlobal;
typedef struct IrReloc IrReloc;
typedef struct IrFunction IrFunction;
typedef struct IrBlock IrBlock;
typedef struct IrInst IrInst;
typedef struct IrAggregate IrAggregate;
typedef struct IrAsm IrAsm;
typedef struct IrSymbolAttr IrSymbolAttr;
typedef struct IrAlias IrAlias;

/*
 * GNU extended asm.  The template and constraint strings are kept as
 * written: their register letters belong to the target, which interprets
 * them.  Each operand carries what any target can need - the address of
 * an lvalue operand (outputs, read-write and memory operands) and the
 * value of an input or read-write operand - with its scalar type.
 */
typedef struct IrAsmOperand {
	char *constraint;
	char *name;		/* [name] symbolic operand, or nil */
	char *pinreg;		/* `register T v __asm__("reg")`: the register, or nil */
	int addr;		/* ptr temporary, or IR_NONE */
	int value;		/* temporary of `type`, or IR_NONE */
	IrType type;
	IrSign sign;
	int isconst;		/* an input that is a constant: constval */
	int64_t constval;
} IrAsmOperand;

struct IrAsm {
	char *tmpl;
	int volatile_;
	int basic;		/* basic asm: the template is not substituted */
	IrAsmOperand *ops;	/* outputs first, then inputs (GNU numbering) */
	int nout, nin;
	char **clobbers;
	int nclobbers;
};

enum { IR_NONE = -1 };	/* no temporary / no slot */

/*
 * A by-value aggregate (struct, union, array member of one): its size,
 * alignment and scalar leaves - every scalar at its byte offset, nested
 * members and array elements flattened, unions overlapping.  Values of an
 * aggregate type live in memory and are handled through pointers; the
 * leaves let each backend apply its own calling convention.  A large
 * aggregate may omit its leaves (nfields == 0 with size > 0).
 */
typedef struct IrField {
	unsigned long offset;
	IrType type;
} IrField;

struct IrAggregate {
	int id;			/* position in the module, for the dump */
	unsigned long size;
	unsigned align;
	IrField *fields;
	int nfields;
	IrAggregate *next;
};

struct IrGlobal {
	IrModule *module;
	char *name;
	IrLinkage linkage;
	unsigned long size;
	unsigned align;
	unsigned char *init;	/* size bytes; 0 = zero-initialised */
	IrReloc *relocs;		/* symbolic words in init, target-sized */
	int nrelocs;
	int defined;		/* storage is defined by this module */
	int has_initializer;
	int readonly;
	int tls;		/* thread-local: one object per thread; ADDRESS
				 * yields the current thread's */
	IrGlobal *next;
};

struct IrReloc {
	unsigned long offset;
	char *target;
	long addend;
};

/*
 * Unit-wide symbol properties, known only once the whole unit is read (a
 * GNU attribute may sit on any declaration of the symbol).  A symbol
 * without an explicit visibility takes the unit's default.
 */
struct IrSymbolAttr {
	char *name;
	int hasvisibility;
	IrVisibility visibility;
	int constructor;	/* run before main */
	int destructor;		/* run at exit */
	IrSymbolAttr *next;
};

/* `name` is another name for `target`, which this unit defines. */
struct IrAlias {
	char *name;
	char *target;
	int weak;
	IrAlias *next;
};

typedef struct IrSlot {
	unsigned long size;
	unsigned align;
} IrSlot;

struct IrFunction {
	IrModule *module;
	char *name;
	IrLinkage linkage;
	IrType ret;
	int variadic;
	/* C: the first argument a call passes as a variadic one (the named
	 * parameters' count) when the prototype ends in `...`; -1 when it
	 * does not, or none is known. Not ABI: variadic says that. */
	int varargfrom;
	/*
	 * Integer extension of narrow (i8/i16) parameters and result at the
	 * ABI boundary: bit k of paramsigned for parameter k, retsign for the
	 * result.  Attributes only; they change no IR semantics.
	 */
	uint64_t paramsigned;
	IrSign retsign;
	/* By-value aggregates: parameter k's temporary (a ptr to the callee's
	 * own copy) has paramaggr[k] != nil; with retaggr the result type is
	 * void and RETURN gives a ptr to the value. */
	IrAggregate **paramaggr;
	IrAggregate *retaggr;
	int regparm;		/* __attribute__((regparm(N))): N, or 0; what it
				 * means is the target's (the Z80 family: the first
				 * N arguments of at most 16 bits in BC, DE, HL) */
	int naked;		/* __attribute__((naked)): no prologue or epilogue,
				 * the body is its asm statements */
	long line;		/* source line given to instructions emitted now */
	long declline;		/* source line of the function's name */

	IrType *temps;		/* type of each temporary */
	int ntemps, captemps;
	int *params;		/* temporaries holding the parameters */
	int nparams, capparams;
	IrSlot *slots;
	int nslots, capslots;

	/*
	 * Alef `par` arms run on the stack of another function and keep
	 * their locals in its frame: frameof is that function, defined in
	 * the same module, whose frame arrives as the arm's first parameter.
	 */
	IrFunction *frameof;

	IrBlock *blocks, *lastblock;	/* none: a declaration */
	int nblocks;
	IrFunction *next;
};

struct IrBlock {
	IrFunction *func;
	int id;
	IrInst *first, *last;
	IrBlock *next;
};

struct IrInst {
	IrBlock *block;
	IrOp op;
	IrType type;		/* result type; operand type for STORE */
	IrSign sign;
	IrPred pred;
	int dst;		/* temporary or IR_NONE */
	int a, b;		/* operand temporaries or IR_NONE */
	uint64_t imm;		/* CONST: integer bits, truncated to type */
	double fimm;		/* CONST: float value */
	unsigned char *fxbits;	/* CONST fx: the exact value in the target's
				 * format (16 bytes), or nil: fimm */
	IrAsm *asmx;		/* ASM */
	IrGlobal *global;	/* ADDRESS of a global */
	IrFunction *callee;	/* ADDRESS of a function / direct CALL */
	int slot;		/* ADDRESS of a stack slot */
	IrFunction *slotowner;	/* ADDRESS through a frame: whose slot it is */
	int *args;		/* CALL arguments */
	int nargs;
	uint64_t argsigned;	/* CALL: bit k = argument k extends as signed */
	int fltptrarg;		/* CALL: a variadic argument points at a floating
				 * object (scanf's %f); an attribute only */
	int tail;		/* CALL in tail position (Alef `become`): the next
				 * instruction returns its result; a backend
				 * may reuse the frame */
	IrAggregate **argaggr;	/* CALL: argument k is a ptr to an aggregate */
	IrAggregate *agg;	/* COPY: what is copied; CALL, VAARG: aggregate
				 * result, stored through the ptr in b */
	long line;		/* source line, 0 = unknown; not part of the dump */
	IrBlock *target[2];	/* BRANCH true/false, JUMP, SWITCH default */
	uint64_t *cases;	/* SWITCH: case values, in a's type */
	IrBlock **casetargets;
	int ncases;
	IrInst *next;
};

struct IrModule {
	char *name;
	IrGlobal *globals, *lastglobal;
	IrFunction *funcs, *lastfunc;
	IrAggregate *aggregates, *lastaggregate;
	int naggregates;
	IrSymbolAttr *attrs, *lastattr;
	IrAlias *aliases, *lastalias;
};

/* Slots used only as scalar variables become temporaries (promote.c);
 * for a backend that keeps no value in a register across instructions
 * otherwise. */
void ir_promote_slots(IrFunction *f);
/* the pure instructions before a call in the order its arguments are
 * pushed, the last first (promote.c) */
void ir_order_call_args(IrFunction *f);
/* a copy that is its source (promote.c) */
void ir_propagate_copies(IrFunction *f);
/* a byte extended for one reader further down: extended there
 * (promote.c) */
void ir_sink_extensions(IrFunction *f);
/* a value copied into a variable as it is computed: computed there
 * (promote.c) */
void ir_coalesce_copies(IrFunction *f);
/* a variable read and then stepped: the step after its readers
 * (promote.c) */
void ir_postincrement(IrFunction *f);

/* Constants folded, common subexpressions of a block computed once, dead
 * pure instructions dropped (opt.c); ptrbits is the pointer width. */
void ir_optimize(IrFunction *f, int ptrbits);
/* Direct calls of small functions replaced by their bodies, for the names
 * body() has one (inline.c). */
void ir_inline(IrFunction *f, const IrFunction *(*body)(const char *name));
/* setjmp and the like: what a register holds may be older than memory. */
int ir_returns_twice(const IrFunction *callee);

/* Construction.  Names are copied.  Allocation failure aborts. */
IrModule *ir_module_new(const char *name);
void ir_module_free(IrModule *m);
IrGlobal *ir_global_new(IrModule *m, const char *name, IrLinkage linkage,
	unsigned long size, unsigned align, const unsigned char *init);
void ir_global_reloc(IrGlobal *g, unsigned long offset, const char *target,
	long addend);
IrFunction *ir_function_new(IrModule *m, const char *name, IrLinkage linkage,
	IrType ret, int variadic);
IrFunction *ir_function_find(const IrModule *m, const char *name);
IrGlobal *ir_global_find(const IrModule *m, const char *name);
/* The attributes of `name`, created empty on first use. */
IrSymbolAttr *ir_symbol_attr(IrModule *m, const char *name);
const IrSymbolAttr *ir_symbol_attr_find(const IrModule *m, const char *name);
IrAlias *ir_alias_new(IrModule *m, const char *name, const char *target, int weak);
/* Drop body, temporaries, parameters and slots: f becomes a declaration
 * (the caller sets its linkage). */
void ir_function_clear(IrFunction *f);
int ir_param(IrFunction *f, IrType type);
/* Fields are copied; n may be 0 for an aggregate described by size only. */
IrAggregate *ir_aggregate_new(IrModule *m, unsigned long size, unsigned align,
	const IrField *fields, int n);
int ir_aggregate_equal(const IrAggregate *a, const IrAggregate *b);
/* A by-value aggregate parameter: returns a ptr temporary to its copy. */
int ir_param_aggregate(IrFunction *f, IrAggregate *agg);
int ir_temp(IrFunction *f, IrType type);
int ir_slot(IrFunction *f, unsigned long size, unsigned align);
IrBlock *ir_block_new(IrFunction *f);

/*
 * Instructions.  ir_emit() appends a raw instruction (all operands
 * IR_NONE) for callers that fill fields themselves, e.g. to assign an
 * existing temporary.  The helpers below allocate a fresh destination
 * temporary of the result type and return it.
 */
IrInst *ir_emit(IrBlock *b, IrOp op, IrType type);
int ir_const_int(IrBlock *b, IrType type, uint64_t value);
int ir_const_float(IrBlock *b, IrType type, double value);
/* An fx constant: `bits` (16 bytes, the target's format) or nil for `value`. */
int ir_const_fx(IrBlock *b, double value, const unsigned char *bits);
int ir_address_global(IrBlock *b, IrGlobal *g);
int ir_address_slot(IrBlock *b, int slot);
int ir_address_function(IrBlock *b, IrFunction *f);
int ir_load(IrBlock *b, IrType type, int ptr);
void ir_store(IrBlock *b, int value, int ptr);
int ir_binary(IrBlock *b, IrOp op, IrSign sign, int x, int y);
int ir_cmp(IrBlock *b, IrPred pred, IrSign sign, IrType result, int x, int y);
int ir_cast(IrBlock *b, IrType type, IrSign sign, int value);
void ir_branch(IrBlock *b, int cond, IrBlock *iftrue, IrBlock *iffalse);
void ir_jump(IrBlock *b, IrBlock *target);
void ir_switch(IrBlock *b, int value, IrBlock *dflt, const uint64_t *values,
	IrBlock *const *targets, int n);
int ir_call(IrBlock *b, IrFunction *callee, const int *args, int nargs);
int ir_call_indirect(IrBlock *b, IrType ret, int fnptr, const int *args, int nargs);
void ir_return(IrBlock *b, int value);
void ir_copy(IrBlock *b, int dst, int src, IrAggregate *agg);
/*
 * Inline asm: ir_asm_new() allocates the description (strings copied,
 * operands IR_NONE), the caller fills each operand, and ir_asm() appends
 * the instruction, which then owns it.
 */
IrAsm *ir_asm_new(const char *tmpl, int nout, int nin, int nclobbers);
void ir_asm_operand(IrAsm *x, int k, const char *constraint, const char *name);
void ir_asm_pin(IrAsm *x, int k, const char *reg);
void ir_asm_clobber(IrAsm *x, int k, const char *reg);
void ir_asm_free(IrAsm *x);
IrInst *ir_asm(IrBlock *b, IrAsm *x);
/* Mark argument k of a CALL as a ptr to an aggregate passed by value. */
void ir_call_aggregate_arg(IrInst *call, int k, IrAggregate *agg);

/* Queries. */
const char *ir_type_name(IrType t);
const char *ir_op_name(IrOp op);
int ir_type_is_int(IrType t);
int ir_type_is_float(IrType t);
unsigned ir_type_bits(IrType t);	/* 0 for void and ptr */
int ir_is_terminator(IrOp op);

/* Deterministic textual form: same module, same bytes. */
void ir_dump(const IrModule *m, FILE *out);
void ir_dump_function(const IrFunction *f, FILE *out);
void ir_dump_aggregates(const IrModule *m, FILE *out);

/*
 * Structural and type verification.  Returns the number of problems; the
 * first one is described in err (when n > 0).
 */
int ir_verify(const IrModule *m, char *err, size_t n);

#endif
