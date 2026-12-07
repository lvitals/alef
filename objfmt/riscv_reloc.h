/*
 * RISC-V instruction-field encode/patch helpers shared by alef-as
 * (walkfields) and alef-ld (reloc patch). Header-only on purpose: both
 * tools already reach fmt/ via a relative #include, and a new .c would
 * force Makefile link-line churn for nothing beyond these handful of
 * pure bit operations.
 *
 * Why these exist at all (the table-driven toolchain): RV64I has no
 * single "load this absolute address" opcode. Materializing a global's
 * address is `lui`+`addi` with the absolute address split hi20/lo12
 * across TWO instruction immediates, including the +0x800 rounding so a
 * negative lo12 still pairs with the matching hi20. RelAbs32/RelPC32/
 * RelAbs64 cannot represent "a slice of an absolute value in one insn
 * field"; RelRiscvHi20/Lo12I (objfmt/reloc.h) can, and these helpers are
 * the single place both the assembler and the linker agree on the
 * scramble/patch arithmetic.
 */
#ifndef ALEF_FMT_RISCV_RELOC_H
#define ALEF_FMT_RISCV_RELOC_H

#include <stdint.h>

static inline uint32_t
riscv_get32le(const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
		((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void
riscv_put32le(unsigned char *p, uint32_t w)
{
	p[0] = (unsigned char)w;
	p[1] = (unsigned char)(w >> 8);
	p[2] = (unsigned char)(w >> 16);
	p[3] = (unsigned char)(w >> 24);
}

/* Absolute address -> U-type hi20 field (with +0x800 lo12 rounding). */
static inline uint32_t
riscv_hi20(uint64_t addr)
{
	return (uint32_t)((addr + 0x800ULL) >> 12);
}

/* Matching signed lo12: addr - (hi20 << 12). Fits in an I-type imm. */
static inline int32_t
riscv_lo12(uint64_t addr)
{
	return (int32_t)(addr - ((uint64_t)riscv_hi20(addr) << 12));
}

/*
 * J-type imm scramble: imm[20|10:1|11|19:12] -> the 20-bit field that
 * lands in bits[31:12] of a jal. `rel` is PC-relative to the START of
 * the instruction (RISC-V convention, not x86's end-of-insn rel32).
 */
static inline uint32_t
riscv_jtype_imm(int32_t rel)
{
	uint32_t imm = (uint32_t)rel;

	return (((imm >> 20) & 1u) << 19) | (((imm >> 1) & 0x3ffu) << 9) |
		(((imm >> 11) & 1u) << 8) | ((imm >> 12) & 0xffu);
}

/* B-type imm_hi scramble: imm[12|10:5] -> bits[31:25]. */
static inline uint32_t
riscv_btype_imm_hi(int32_t rel)
{
	uint32_t imm = (uint32_t)rel;

	return (((imm >> 12) & 1u) << 6) | ((imm >> 5) & 0x3fu);
}

/* B-type imm_lo scramble: imm[4:1|11] -> bits[11:7]. */
static inline uint32_t
riscv_btype_imm_lo(int32_t rel)
{
	uint32_t imm = (uint32_t)rel;

	return (((imm >> 1) & 0xfu) << 1) | ((imm >> 11) & 1u);
}

static inline void
riscv_patch_hi20(unsigned char *slot, uint64_t addr)
{
	uint32_t w = riscv_get32le(slot);

	w = (w & 0xfffu) | (riscv_hi20(addr) << 12);
	riscv_put32le(slot, w);
}

static inline void
riscv_patch_lo12i(unsigned char *slot, uint64_t addr)
{
	uint32_t w = riscv_get32le(slot);
	uint32_t lo = (uint32_t)riscv_lo12(addr) & 0xfffu;

	w = (w & 0xfffffu) | (lo << 20);
	riscv_put32le(slot, w);
}

static inline void
riscv_patch_jal(unsigned char *slot, int32_t rel)
{
	uint32_t w = riscv_get32le(slot);

	w = (w & 0xfffu) | (riscv_jtype_imm(rel) << 12);
	riscv_put32le(slot, w);
}

static inline void
riscv_patch_branch(unsigned char *slot, int32_t rel)
{
	uint32_t w = riscv_get32le(slot);

	/* Clear imm_hi (31:25) and imm_lo (11:7), then OR scrambled bits. */
	w &= ~(((uint32_t)0x7f << 25) | ((uint32_t)0x1f << 7));
	w |= (riscv_btype_imm_hi(rel) << 25) | (riscv_btype_imm_lo(rel) << 7);
	riscv_put32le(slot, w);
}

#endif
