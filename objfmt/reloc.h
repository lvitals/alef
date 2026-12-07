/*
 * One link-time fixup: `offset` bytes into an encoder's own output
 * buffer holds a placeholder (0) that a linker must overwrite with
 * symbol `name`'s real, final address once every object file is
 * merged. Extracted out of alef-cc/amd64/six.h (this project's own
 * amd64 backend's Inst/Adres IR) into this small, architecture-
 * neutral header so alef-cc, alef-as, and alef-ld can all share ONE
 * definition instead of each carrying their own, incompatible copy -
 * the actual reason it moved here rather than just being duplicated:
 * `objfmt/obj6.h`'s own `Obj6Reloc.type` field needs the exact same enum
 * values `six.h` already produces (native.c constructs `Reloc` values
 * tagged `RelAbs32`/`RelPC32` and hands them straight to
 * `six_object()`, which stores them in an `Obj6Reloc` - two
 * independent enums with the same names but different values would
 * silently corrupt every relocation). `six.h` now includes this file
 * instead of defining its own copy - same values, same struct layout,
 * zero behavior change for anything that already used `Reloc`.
 *
 * `type`: `RelAbs32` (a Dabs/Dconst-shaped operand - the last 4 bytes
 * ARE the address, sign-extended) or `RelPC32` (an unresolved
 * call/jump target - the last 4 bytes are a rel32 relative to the
 * byte right after the patched instruction) or `RelAbs64` (a full
 * 8-byte pointer slot in DATA, not a 4-byte instruction operand - a
 * real function's address held in a data slot, e.g. a `luaL_Reg`-
 * shaped table entry, needs the wider width) or `RelAbs16` (a real
 * Z80/8080-family absolute address - `JP nn`/`CALL nn`/`LD (nn),rr`
 * all take a genuine 16-bit absolute address, this ISA's own native
 * pointer width; `isa/tables/z80.tab`'s own real trigger for adding
 * this - x86-64/RISC-V never needed anything narrower than 32 bits).
 * `RelAbs16` is appended at the END of this enum on purpose: every
 * existing user of `RelAbs32`=0/`RelPC32`=1/`RelAbs64`=2 (native.c/
 * asm6.c/alef-as/alef-ld, all pre-dating this addition) keeps the
 * exact same numeric values it already relies on.
 *
 * RISC-V absolute/PC-relative field relocs are likewise APPENDED so
 * every prior numeric value stays stable:
 *   RelRiscvHi20   - patch bits[31:12] of a 32-bit U-type insn
 *                    (lui/auipc) at `offset` (insn start) with
 *                    hi20 = (addr + 0x800) >> 12
 *   RelRiscvLo12I  - patch bits[31:20] of a 32-bit I-type insn
 *                    (addi/load/jalr) with the matching signed lo12
 *   RelRiscvJal    - patch J-type PC-relative imm (relative to insn
 *                    start, RISC-V convention - NOT x86 end-of-insn)
 *   RelRiscvBranch - same for B-type PC-relative imm
 * See objfmt/riscv_reloc.h for the shared scramble/patch arithmetic.
 */
#ifndef ALEF_FMT_RELOC_H
#define ALEF_FMT_RELOC_H

enum {
	RelAbs32,
	RelPC32,
	RelAbs64,
	RelAbs16,
	RelRiscvHi20,
	RelRiscvLo12I,
	RelRiscvJal,
	RelRiscvBranch,
	RelTpoff32,	/* signed 32-bit offset of a TLS symbol from the thread
			 * pointer (x86-64 local-exec, %fs:0 + value) */
	/*
	 * Position-independent code. Unlike RelPC32
	 * (implicitly relative to the end of its own 4-byte field), these
	 * follow ELF's own x86-64 arithmetic: `offset` is the field P, and
	 * the stored value is S + addend - P, so an instruction with bytes
	 * after the displacement (`movl $1, g(%rip)`) says so in addend.
	 */
	RelPCRel32,	/* sym(%rip) data reference   (R_X86_64_PC32) */
	RelGotPCRel32,	/* sym@GOTPCREL(%rip) in `mov` (R_X86_64_GOTPCREL);
			 * a linker may relax it to `lea sym(%rip)` */
	RelPlt32,	/* call/jmp sym@PLT           (R_X86_64_PLT32) */
	RelGotTpoff32,	/* `add sym@GOTTPOFF(%rip), %reg`: the GOT entry holding
			 * a TLS symbol's offset from the thread pointer
			 * (R_X86_64_GOTTPOFF, initial-exec; S + A - P like the
			 * three above, S being that GOT entry) */
	/*
	 * RISC-V position-independent address, `auipc rd,sym` then `addi
	 * rd,rd,sym`: both fields take the one value S + A - P measured
	 * from the auipc - its own hi20 (R_RISCV_PCREL_HI20), and the lo12
	 * of the following I-type instruction (R_RISCV_PCREL_LO12_I), whose
	 * addend (+4) moves P back to the auipc.
	 */
	RelRiscvPcrelHi20,
	RelRiscvPcrelLo12I,
	/*
	 * One byte of a 16-bit address: its low half and its high half
	 * (`ld (hl),sym & 0xFF` ... `ld (hl),sym >> 8` on the Z80 family,
	 * an address stored a byte at a time).
	 */
	RelAbsLo8,
	RelAbsHi8
};

typedef struct Reloc Reloc;
struct Reloc
{
	long	offset;
	char	*name;
	int	type;
};

#endif
