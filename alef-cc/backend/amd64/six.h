/*
 * This project's own file - modeled on the SHAPE of Plan9-Archive/
 * alef's per-architecture Inst/Adres pair (alef-orig's sys/src/alef/
 * 8/machdep.h:81-106 - see the plan's the native backend for the exact citation)
 * but for amd64/System V, not 386: 16 general-purpose registers
 * instead of 4, 64-bit operands throughout instead of 32, no x87
 * float stack. This header is the seam between "what instruction do
 * I want" (an Inst, built by the Alef IR instruction selector,
 * select.c) and "what bytes does that instruction actually encode to" -
 * asm6.c.
 *
 * Deliberately small: only the handful of instructions the first
 * working vertical slice needs (move a constant, move/add/subtract
 * between registers, return, raw syscall). Every real instruction
 * this backend eventually needs gets added here as the code that
 * needs it gets written - no speculative opcode table.
 */
#ifndef ALEF_SIX_H
#define ALEF_SIX_H

/*
 * Register numbers double as their x86-64 machine encoding (the
 * 4-bit field ModRM/REX split into 3 low bits + 1 REX bit) - see
 * asm6.c's modrm()/rex() for exactly how. R8-R15 are the ones REX
 * actually exists for; RAX-RDI predate REX and need no prefix bit to
 * reach.
 */
enum
{
	Rax, Rcx, Rdx, Rbx, Rsp, Rbp, Rsi, Rdi,
	R8, R9, R10, R11, R12, R13, R14, R15,
	Nreg6,
};

/* Physical-register masks shared by liveness and the allocator stages. */
#define SIX_GPR(r) (1ULL << (r))
#define SIX_XMM(r) (1ULL << (16+(r)))
#define SIX_SYSV_CALLER_GP (SIX_GPR(Rax)|SIX_GPR(Rcx)|SIX_GPR(Rdx)|SIX_GPR(Rsi)|SIX_GPR(Rdi)|SIX_GPR(R8)|SIX_GPR(R9)|SIX_GPR(R10)|SIX_GPR(R11))
#define SIX_SYSV_CALLEE_GP (SIX_GPR(Rbx)|SIX_GPR(Rsp)|SIX_GPR(Rbp)|SIX_GPR(R12)|SIX_GPR(R13)|SIX_GPR(R14)|SIX_GPR(R15))
#define SIX_RESERVED_GP (SIX_GPR(Rsp)|SIX_GPR(Rbp))
#define SIX_SYSV_CALLER_XMM (0xffULL << 16)

/*
 * The SSE2 register file (XMM0-XMM7 only - the eight this backend
 * ever needs: the SysV ABI's own 8 float argument registers, XMM0
 * also doubling as the float return register, same as RAX/int) - a
 * completely SEPARATE numbering from Rax..R15 above, reused starting
 * at 0 again rather than continuing the same enum: every opcode that
 * touches an XMM register (AMOVSD/AADDSD/.../ACVTSI2SD/ACVTTSD2SI,
 * below) only EVER means "this Adres.reg is an XMM index" for that
 * specific operand slot, never ambiguous with a GP one - amd64 itself
 * has two entirely separate physical register files here, ModRM's
 * reg/rm fields just happen to be the same 3 bits either way (XMM0-7
 * never needs REX.R/B - only XMM8-15 would, not used by this backend
 * at all). CVTSI2SD/CVTTSD2SI are the one opcode PAIR with one XMM and
 * one GP operand at once - dst/src's own meaning there says which
 * field is which register file, exactly like this file's own existing
 * convention for e.g. AIDIV (dst is always the divisor, a GP reg,
 * despite dividend/remainder being implicit elsewhere).
 */
enum
{
	Xmm0, Xmm1, Xmm2, Xmm3, Xmm4, Xmm5, Xmm6, Xmm7,
};

/*
 * Adres: one operand. A register, a signed 32-bit immediate (sign-
 * extended to the operand's real width, same as x86-64's own imm32
 * forms), [RBP+disp32] (a local variable's stack slot), or [disp32]
 * with no base register at all - a GLOBAL variable's own fixed,
 * absolute address (emit.c's globaloff()/elf64.c's Elf64DataBase).
 * That last one needs no relocation to be correct WHEN the symbol is
 * defined in THIS file: unlike a real multi-file linker's job, this
 * file's own data segment is laid out and given its one fixed load
 * address before a single instruction is encoded (elf64.c writes
 * exactly one ET_EXEC, no dynamic loader involved), so a LOCAL global's
 * real, final address is already a known constant by the time select.c
 * builds the Inst that references it - see Dabs's own encoding note in
 * asm6.c.
 *
 * `sym`, when non-nil on a Dconst or Dabs operand, means the opposite:
 * `ival` is only a placeholder (0) - the real value is symbol `sym`'s
 * own address, not known until a separate object file defining it is
 * linked in (object.c's six_object()/link.c's linker, not this
 * file). Sym's own address always lands in the LAST 4 bytes of
 * whichever instruction it's part of, sign-extended the same way an
 * ordinary Dabs/Dconst already is (see every encXXX() function's own
 * `putimm32` call) - six_encode() relies on that uniform shape to
 * record exactly where a relocation belongs without asm6.c's encoders
 * needing to know or care that the value isn't final yet.
 */
enum
{
	Dnone,
	Dreg,
	Dconst,
	Dmem,	/* [reg+index*scale+ival] - ival may be negative (locals) */
	Dabs,	/* [ival] - no base register at all (a global's own absolute address) */
	Dlabel,	/* ival is a label id (see ALABEL/six_encode()'s two-pass note) */
};

typedef struct Adres Adres;
struct Adres
{
	char	type;	/* Dreg, Dconst, Dmem, Dabs */
	char	reg;	/* Dreg: one of Rax.. above. Dmem: base register (always Rbp today) */
	long	ival;	/* Dconst: the immediate. Dmem: the displacement. Dabs: the absolute address */
	char	*sym;	/* non-nil on Dconst/Dabs: real value isn't known till link time - see above */
	char	index;	/* Dmem with a scale: the index register (never Rsp) */
	char	scale;	/* Dmem: 1, 2, 4, 8, or 0 for no index */
	char	got;	/* Dconst+sym under six_pic: load sym's address from its GOT entry */
};

/*
 * Opcodes. Width is a separate field on Inst (below), not baked into
 * the opcode name, unlike alef-orig's 8/ (AMOVL vs AMOVQ etc.) -
 * amd64's own encoding already separates "which operation" from
 * "what width" (REX.W is one bit), so this header mirrors that
 * instead of multiplying opcode names by width.
 */
enum
{
	AMOV,		/* dst = src (src: Dreg/Dconst/Dmem, dst: Dreg or Dmem - never both memory) */
	ALEA,		/* dst = &src (dst: Dreg, src: Dmem - address, never a real memory access) */
	/*
	 * dst(64-bit) = sign-extend(src(32-bit)) - select.c's OCONV case,
	 * widening a SIGNED source (an unsigned/pointer one needs nothing
	 * real here, amd64 already zero-extends a 32-bit register write
	 * for free - see that case's own note). A real, dedicated amd64
	 * opcode (0x63, REX.W - the "MOVSXD" mnemonic some assemblers
	 * use, not the more general 0F BE/BF MOVSX family, which only
	 * covers 8/16-bit sources), not a synthesized sequence - REX.W is
	 * always set (that's what makes it 64-bit in the first place), so
	 * unlike every other opcode here it needs no conditional REX.
	 */
	AMOVSXD,	/* dst = sign-extend(src) - both Dreg, dst 64-bit, src 32-bit */
	/*
	 * The general 0F B6/B7/BE/BF MOVZX/MOVSX family AMOVSXD's own note
	 * above already flagged as a real, separate gap: widening an
	 * 8/16-bit SOURCE up to a 32/64-bit destination - the selector's own
	 * OCONV case, real C's usual arithmetic promotion (`byte`/`short`
	 * operands widened to `int` before `+`/`==`/... - lapi.c's own
	 * everyday C). `width` (like every other opcode here) is the
	 * DESTINATION's width (4 or 8, REX.W picks between them exactly
	 * like AADD/... already do) - the SOURCE's own width is baked into
	 * which of these four opcodes gets picked, not a separate field,
	 * matching this whole file's own "opcode name encodes the fixed
	 * shape, `width` only ever varies what's genuinely still a choice"
	 * style (ACWD/AIDIV's own note makes the same call for their own
	 * always-RAX/RDX operands).
	 *
	 * Genuinely NOT the same as "the free zero-extend" AADD/.../AMOV
	 * already get moving 32->64 (any 32-bit register WRITE
	 * architecturally clears its own register's upper 32 bits) - an
	 * 8/16-bit write does NOT do the analogous thing to ITS own
	 * register's remaining bits (`MOV AL, ...` leaves AH/the rest of
	 * EAX exactly as it was, a real, separate x86-64 quirk from the
	 * 32-bit case) - a genuinely real instruction is needed here,
	 * every time, both signed and unsigned, not an occasional
	 * optimization.
	 */
	AMOVZXB,	/* dst = zero-extend(src's low 8 bits) - both Dreg */
	AMOVZXW,	/* dst = zero-extend(src's low 16 bits) - both Dreg */
	AMOVSXB,	/* dst = sign-extend(src's low 8 bits) - both Dreg */
	AMOVSXW,	/* dst = sign-extend(src's low 16 bits) - both Dreg */
	/* AADD, ASUB, AIMUL, AAND, AOR, AXOR and ACMP also take a Dconst
	 * source at widths 4 and 8: a sign-extended imm32 */
	AADD,		/* dst = dst + src */
	ASUB,		/* dst = dst - src */
	AIMUL,		/* dst = dst * src */
	/* dst = dst & / | / ^ src (src: Dreg only) - the selector's own
	 * OLAND/OLOR/OXOR. Same reg-reg opcode shape as AADD/ASUB (Intel's
	 * own 0x20-0x39 arithmetic/logical opcode block is one uniform
	 * pattern - r/m8,r8 always exactly one less than r/m32,r32, same
	 * as ADD/SUB/CMP already are), so these get the width==1 byte form
	 * for free too, no separate encoder work needed for that. */
	AAND,
	AOR,
	AXOR,
	/*
	 * Division/modulo (the selector's own ODIV/OMOD) - genuinely two
	 * instructions, not one, and neither fits this file's usual
	 * dst/src shape: amd64's IDIV takes ONE explicit operand (the
	 * divisor - dst here) and always divides the IMPLICIT 128-bit
	 * RDX:RAX pair by it, leaving the quotient in RAX and the
	 * remainder in RDX - both fixed, not general-purpose scratch
	 * registers the caller picks. ACWD sign-extends RAX into RDX:RAX
	 * first (CDQ for a 32-bit dividend, CQO for 64-bit - same opcode,
	 * REX.W is the only difference, exactly like every other width-
	 * dependent opcode already in this file) - has to run
	 * immediately before AIDIV, with nothing else touching RAX/RDX in
	 * between (the selector's own ODIV/OMOD case only ever uses this at
	 * expression depth 0, where scratch[0]/scratch[1] already ARE
	 * Rax/Rcx - see that case's own note on why no register conflict
	 * is possible there).
	 */
	ACWD,		/* sign-extend RAX into RDX:RAX (no operands - always RAX/RDX) */
	AIDIV,		/* RDX:RAX / dst -> quotient in RAX, remainder in RDX (dst: Dreg, the divisor), SIGNED */
	/*
	 * Unsigned counterpart to AIDIV - real x86-64 has two genuinely
	 * different divide opcodes (0xF7 /7 IDIV, signed, vs 0xF7 /6 DIV,
	 * unsigned), not one opcode that behaves differently by context -
	 * this backend used to only ever emit AIDIV, regardless of the
	 * real (possibly unsigned) operand type - a real, confirmed bug
	 * this session found the hard way: llimits.h's own real trigger,
	 * unmodified Lua 5.4's `MAX_SIZET / (sizeof(Value)+1)` (an
	 * `unsigned long` divided by a small positive constant) - the
	 * dividend's own top bit is set (`MAX_SIZET` is all-ones, every
	 * real "biggest unsigned value" idiom's shape), so AIDIV's SIGNED
	 * semantics read it as -1, and integer division truncating -1/9
	 * toward zero gives exactly 0. Needs the dividend's own top half
	 * (RDX) genuinely ZEROED first, not sign-extended via ACWD - see
	 * the selector's own ODIV/OMOD case for how the two paths now diverge.
	 */
	ADIV,		/* RDX:RAX / dst -> quotient in RAX, remainder in RDX (dst: Dreg, the divisor), UNSIGNED */
	/*
	 * Shifts (the selector's own OALSH/OARSH) - same "one fixed, implicit
	 * register" shape as IDIV/CWD just above: amd64's shift-by-CL
	 * forms (opcode 0xD3, same Group-2 shape ASUBI's own 0x81 comes
	 * from, just a different /digit - /4 SHL, /5 SHR, /7 SAR) always
	 * read the shift COUNT from CL specifically, never a general
	 * operand - `dst` is the only real operand here (the value being
	 * shifted, shifted in place); the count's own value simply has to
	 * already be sitting in RCX by the time this runs (the selector's own
	 * OALSH/OARSH case evaluates the count via gen_expr(n->right, 1) -
	 * scratch[1] IS Rcx, same reasoning as ODIV/OMOD's own note on
	 * scratch[0]/[1] doubling as Rax/Rcx). ASHR (logical, unsigned)
	 * vs ASAR (arithmetic, signed) is a real choice with no single
	 * "right" answer C itself makes for a plain `int` - the selector's own
	 * case picks based on the LEFT operand's type, same MUNSIGNED
	 * check type.c's condchk() already uses for OLT/OGT's own OLO/OHI
	 * rewrite.
	 */
	ASHL,		/* dst = dst << CL (dst: Dreg), or << src when src is a Dconst */
	ASHR,		/* dst = dst >> CL, logical/unsigned */
	ASAR,		/* dst = dst >> CL, arithmetic/signed */
	ASUBI,		/* dst = dst - src.ival (dst: Dreg, e.g. Rsp; src: Dconst) - stack frame setup only */
	APUSH,		/* push dst (Dreg) */
	APOP,		/* pop dst (Dreg) */
	ARET,
	ASYSCALL,
	/*
	 * Raw, already-assembled machine code: GNU inline asm (select.c's
	 * asmlower()) is substituted into text, assembled by the
	 * target's own isa/tables encoder (alef-as/asmlib.c), and the
	 * resulting bytes ride the Inst chain verbatim - `raw`/`nraw`,
	 * plus any symbol references the assembler could not resolve
	 * inside the block (`rrel`/`nrrel`: offsets relative to the start
	 * of `raw`, six_encode() rebases them onto the final code buffer).
	 */
	ARAW,

	/*
	 * Control flow, all resolved by six_encode()'s own two-pass label
	 * patching (see its header there) - a label is just a small
	 * non-negative int (Maxlabels-bounded) the caller (select.c)
	 * hands out; ALABEL marks where one lands (zero-length: it isn't
	 * a real instruction, just a position marker consumed entirely at
	 * encode time), the others jump to one (dst.type=Dlabel,
	 * dst.ival=that id). Conditional jumps test the flags ACMP set -
	 * signed comparisons throughout (matching Alef's own `int`).
	 */
	ACMP,		/* compare dst,src (dst: Dreg) - sets flags, changes neither operand */
	AJMP,		/* unconditional jump to dst (Dlabel) */
	AJMPR,		/* indirect jump through dst (Dreg) - JMP r/m64 (0xFF /4) */
	ACALL,		/* near call to dst (Dlabel) - pushes the return address, same rel32 shape as AJMP */
	ACALLR,		/* indirect call through dst (Dreg) - CALL r/m64 (0xFF /2), for a real call through a function POINTER (docall()'s own note on why this needs its own opcode instead of overloading ACALL's Dlabel-only shape) */
	/*
	 * LEA dst(Dreg), [rip+src(Dlabel)] - loads a LABEL's own runtime
	 * ADDRESS into dst, as a real VALUE (gen_expr()'s own ONAME case,
	 * for a bare function name used as a value/argument - real C's
	 * function-to-pointer decay, e.g. a `luaL_Reg` table entry or a
	 * callback registered by name - `luaL_something(add)`, not
	 * `luaL_something(add(1,2))`). Deliberately the SAME rel32-from-
	 * labeloff[]/externlabel[] machinery AJMP/ACALL already have (see
	 * six_encode()'s own note): a RIP-relative LEA's disp32 is
	 * mechanically identical to a CALL's rel32 - both just "signed
	 * displacement from the end of THIS instruction to the target" -
	 * so an as-yet-undefined function referenced this way composes
	 * for free with the EXISTING RelPC32 relocation an unresolved
	 * CALL to it would already get.
	 */
	ALEAPC,
	AJEQ,		/* jump to dst (Dlabel) if the last ACMP's operands were equal */
	AJNE,		/* ... not equal */
	AJP,		/* ... parity set (unordered after UCOMISD) */
	AJLT,		/* ... dst < src (signed) */
	AJLE,		/* ... dst <= src (signed) */
	AJGT,		/* ... dst > src (signed) */
	AJGE,		/* ... dst >= src (signed) */
	/*
	 * ... unsigned versions - a real, different flag test on amd64
	 * (CF, not SF!=OF), needed once type.c's condchk() rewrites
	 * OLT/OGT/OLEQ/OGEQ into OLO/OHI/OLOS/OHIS for an unsigned-typed
	 * comparison (the selector's own jumpfalse()/jumptrue()). Named after
	 * those Alef opcodes directly (LOwer/HIgher/-or-Same), not x86's
	 * own JB/JA/JBE/JAE mnemonics, to keep the correspondence obvious
	 * at the one call site that picks between them.
	 */
	AJLO,		/* ... dst < src (unsigned) */
	AJLOS,		/* ... dst <= src (unsigned) */
	AJHI,		/* ... dst > src (unsigned) */
	AJHIS,		/* ... dst >= src (unsigned) */
	/*
	 * Scalar double-precision float family (SSE2 - the only FP unit
	 * this ABI ever uses on amd64, no x87 stack) - lobject.c's own
	 * real trigger, unmodified Lua 5.4 (`va_arg` of `lua_Number`,
	 * `double` by default - this backend had NO float support
	 * whatsoever before this). dst/src are always Xmm0-7 (Dreg) for
	 * AMOVSD/AADDSD/AASUBSD/AMULSD/ADIVSD/AUCOMISD, EXCEPT AMOVSD's own
	 * Dmem/Dabs forms (a float local's stack slot, or a float global/
	 * constant's absolute address - same Dmem/Dabs shapes AMOV already
	 * has for GP registers, just the SSE encoding instead). All of
	 * these use a MANDATORY prefix byte (F2 or 66, selecting the
	 * scalar-double SSE variant among several opcode-0F-xx families
	 * that share the same second byte) - unlike AMOV's own 0x66, which
	 * is conditional on 16-bit width, this one is ALWAYS emitted
	 * regardless of width (always 8, a double, every time).
	 */
	AMOVSD,		/* dst = src (float load/store/reg-move - Dreg/Dmem/Dabs, mirrors AMOV) */
	AADDSD,		/* dst += src (both Dreg) */
	ASUBSD,		/* dst -= src (both Dreg) */
	AXORPD,		/* dst ^= src (both Dreg; used to negate a double) */
	AMULSD,		/* dst *= src (both Dreg) */
	ADIVSD,		/* dst /= src (both Dreg) */
	/*
	 * UCOMISD dst,src (both Dreg) - compares two doubles, sets EFLAGS
	 * the SAME way an unsigned integer CMP would (ZF=equal, CF=dst<src)
	 * - jumpfalse()/jumptrue() (select.c) reuse AJEQ/AJNE/AJLO/AJLOS/
	 * AJHI/AJHIS DIRECTLY for a float comparison, no new jump opcodes
	 * needed at all. Simplification, not a bug: a real UCOMISD also
	 * sets PF=1 on an unordered (NaN) result, which a fully IEEE-754-
	 * correct `==`/`!=` would need to check too (NaN compares unequal
	 * to everything, including itself) - not done here; every
	 * comparison below silently treats a NaN operand as ordinary,
	 * matching neither an ideal nor a broken implementation exactly,
	 * documented as a known gap rather than guessed silently right.
	 */
	AUCOMISD,
	ACVTSI2SD,	/* dst(Dreg, Xmm) = (double)src(Dreg, GP - int32 or, with rexw, int64) */
	/*
	 * Single precision (C `float`, TSFLOAT). AMOVSD/AADDSD/ASUBSD/AMULSD/
	 * ADIVSD/AUCOMISD/AXORPD keep their names but take `width` 4 for the
	 * single-precision form (F3 prefix instead of F2; UCOMISS has no
	 * prefix at all) - asm6.c. The conversions between the two
	 * precisions, and the int<->single ones (whose `width` already means
	 * the GP operand's size), are their own opcodes.
	 */
	/*
	 * x87 (C `long double`, 80-bit extended). The register stack is only
	 * ever used inside ONE expression (select.c's gen_lexpr()); it is
	 * empty between statements and at every call, as the ABI demands.
	 * `width` picks the memory operand's size: AFLD/AFSTP 4 (single),
	 * 8 (double), 16 (extended, stored in 16 bytes); AFILD/AFISTTP 4/8
	 * (32/64-bit integer; FISTTP truncates, C's cast semantics). The
	 * memory operand is `src` (AFLD, AFILD) or `dst` (AFSTP, AFISTTP);
	 * Dmem (never an rsp base - no SIB) or Dabs. AFOP is any operand-
	 * less x87 instruction, its two opcode bytes in `src.ival`
	 * (fchs D9E0, fabs D9E1, fsqrt D9FA, fld1 D9E8, fldz D9EE, faddp
	 * DEC1, fmulp DEC9, fsubp DEE9 [st1 -= st0], fdivp DEF9,
	 * fucomip DFE9, fstp st0 DDD8, fxch D9C9).
	 */
	AFLD,
	AFSTP,
	AFILD,
	AFISTTP,
	AFOP,
	ACVTSS2SD,	/* dst(Xmm) = (double)src(Xmm, single) */
	ACVTSD2SS,	/* dst(Xmm) = (float)src(Xmm, double) */
	ACVTSI2SS,	/* dst(Xmm) = (float)src(GP int32/int64 by `width`) */
	ACVTTSS2SI,	/* dst(GP) = (int32/int64 by `width`)src(Xmm, single), truncating */
	ACVTTSD2SI,	/* dst(Dreg, GP) = (int32 or, with rexw, int64)src(Dreg, Xmm) - truncating, real C's own (int)d cast semantics */
	ALABEL,		/* defines the label named by dst (Dlabel) at this point */
};

/*
 * Upper bound on how many distinct label ids one Inst chain can use -
 * shared with asm6.c's own internal labeloff[] sizing (used to be a
 * private asm6.c constant; six_encode()'s own optional labeloff[]
 * out-param, added for six_object()'s benefit - see its own note
 * there - needs the caller and asm6.c to agree on a size, so this
 * moved here). 256 was this project's own original smoke-test-scale
 * size (same "no speculative sizing" reasoning as the selector's own
 * Maxfuncs/Maxcodebuf notes) - newlabel() (select.c) hands out ONE
 * per control-flow construct (if/while/for/switch case/...) for the
 * WHOLE file, never resetting per function, so a real, many-function
 * source file exceeds 256 easily; sized for a real file now, not a
 * first vertical slice.
 */
enum { Maxlabels = 1<<22 };	/* -fsanitize= checks add blocks: a few per operation */

typedef struct Inst Inst;
struct Inst
{
	int	op;
	int	width;	/* 4 (32-bit) or 8 (64-bit) - which of dst/src this operates on */
	Adres	dst;
	Adres	src;
	unsigned char	*raw;		/* ARAW only */
	int	nraw;
	struct Reloc	*rrel;
	int	nrrel;
	unsigned long long use;	/* physical-register liveness, filled by six_liveness */
	unsigned long long def;
	unsigned long long livein;
	unsigned long long liveout;
	unsigned long long calluse;	/* exact ABI argument mask; zero means conservative/unknown */
	Inst	*next;
};

/* The physical registers one instruction reads and writes; a call to an
 * unknown callee, and inline machine code, are taken conservatively. */
void six_usedef(Inst *in, unsigned long long *use, unsigned long long *def);

/* Analyze the complete control-flow graph in `first`; returns its Inst count. */
int six_liveness(Inst *first);

/*
 * Reloc/RelAbs32/RelPC32/RelAbs64: moved to ../../fmt/reloc.h this
 * session (see its own header comment for the full why) - obj6.h
 * needs the exact same type, and duplicating it risked the two enums
 * silently drifting apart. six_encode()'s own output buffer note
 * still applies unchanged: `offset` bytes into it holds a placeholder
 * (0) a linker must overwrite with symbol `name`'s real address -
 * `type` says how, see Adres's own note on `sym` above for where
 * these come from and objfmt/reloc.h for what each type means.
 */
#include "../../../objfmt/reloc.h"

/*
 * Encodes the Inst chain starting at `first` into `buf` (caller-
 * supplied, `cap` bytes). Returns the number of bytes written, or -1
 * on failure (nothing partial is left in `buf` in that case - check
 * before trusting buf's contents) - either `cap` was too small, too
 * many relocations for `maxrelocs`, or a jump/call/entrylabel
 * referenced a label id no ALABEL in the chain ever defined AND that
 * isn't listed in externlabel[] either (a real bug in the caller, not
 * a legitimate extern reference). Pure function: no hidden global
 * state (labeloff is a local array good for exactly this one call -
 * see asm6.c) - that's what makes it independently testable ahead of
 * instruction selection existing at all (see tests/unit/test_six.c).
 *
 * entrylabel: pass -1 (and any dummy for entryoff, e.g. nil) unless
 * the caller specifically needs one label's resolved offset back out
 * (select.c: which function is the ELF entry point once more than one
 * function shares this same Inst chain - see this function's own note
 * in asm6.c).
 *
 * externlabel[0..nextern): label ids that are ALLOWED to still be
 * unresolved after pass 1 (no ALABEL ever defined them in this chain)
 * - each paired with externname[i], the real symbol name a relocation
 * should target. select.c builds this from whichever funcs[] entries
 * never got a body in this file (six_func() never called for them) -
 * see its own funclabel()/markdefined() notes. Pass nil/nil/0 for a
 * chain with no legitimate forward-external calls at all (every
 * existing caller before this - a fully self-contained executable
 * can't have any).
 *
 * relocs[0..maxrelocs): caller-supplied output buffer, filled with one
 * Reloc per Dabs/Dconst operand carrying a non-nil `sym`, or per
 * ACALL/AJMP/Jcc that resolved against externlabel[] instead of a
 * local ALABEL. *nrelocs (if non-nil) receives how many were written.
 * Pass nil/0/nil when the caller knows the chain can have none (same
 * cases as externlabel above) - relocs then simply must stay empty or
 * this call fails exactly like running out of `cap` would.
 *
 * outlabeloff: when non-nil, a caller-supplied `long[Maxlabels]`
 * filled with EVERY label's own resolved offset (or -1, same meaning
 * as this function's own internal labeloff[] - never defined in this
 * chain) - six_object()'s own way to look up more than one function's
 * entry point after a single encode pass, without encoding the same
 * chain over again per function the way a repeated entrylabel/entryoff
 * call would.
 */
/*
 * six_pic: encode for position-independent code - every global named by
 * symbol is reached [rip+disp32] (RelPCRel32) and every out-of-file call
 * is RelPlt32. An operand shape with no position-independent encoding
 * makes six_encode() fail with six_picfail naming the symbol.
 */
extern int six_pic;
extern char *six_picfail;

/*
 * six_localsym, when set: whether `name` is defined in the object being
 * encoded. Data defined elsewhere may live in another module, which no
 * fixed or rip-relative displacement can reach: its address is loaded
 * from the GOT instead (`mov sym@GOTPCREL(%rip), r`, which the
 * linker relaxes back to `lea` when the symbol turns out to be linked
 * in), into a register six_liveness() shows dead at that point.
 */
extern int (*six_localsym)(char *name);

/*
 * Liveness, then six_localsym's GOT rewrite: what six_encode() does
 * first, for a caller printing the same chain as assembly text instead.
 * Returns -1 on failure (six_picfail names the symbol when that is why).
 */
int six_prepare(Inst *first);

long six_encode(Inst *first, unsigned char *buf, long cap, long entrylabel, long *entryoff,
	long *externlabel, char **externname, int nextern,
	Reloc *relocs, int maxrelocs, int *nrelocs, long *outlabeloff);

#endif
