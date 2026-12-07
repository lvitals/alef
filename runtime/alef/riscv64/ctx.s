# libalef context switch, RISC-V: a function preserves ra, sp and the
# saved registers s0-s11 (the standard calling convention); this code
# generator keeps floating point in software, so no f register is live.
#
#   void __alef_swtch(void **save, void *sp)     a0 = save, a1 = sp
#   void *__alef_stackinit(char *top)           a0 = top
.text
.globl __alef_swtch
__alef_swtch:
	addi sp,sp,-112
	sd sp,ra,0
	sd sp,s0,8
	sd sp,s1,16
	sd sp,s2,24
	sd sp,s3,32
	sd sp,s4,40
	sd sp,s5,48
	sd sp,s6,56
	sd sp,s7,64
	sd sp,s8,72
	sd sp,s9,80
	sd sp,s10,88
	sd sp,s11,96
	sd a0,sp,0
	addi sp,a1,0
	ld ra,sp,0
	ld s0,sp,8
	ld s1,sp,16
	ld s2,sp,24
	ld s3,sp,32
	ld s4,sp,40
	ld s5,sp,48
	ld s6,sp,56
	ld s7,sp,64
	ld s8,sp,72
	ld s9,sp,80
	ld s10,sp,88
	ld s11,sp,96
	addi sp,sp,112
	jalr zero,ra,0

.globl __alef_stackinit
__alef_stackinit:
	andi a0,a0,-16
	addi a0,a0,-112
	auipc t0,__alef_start
	addi t0,t0,__alef_start
	sd a0,t0,0
	jalr zero,ra,0

__alef_start:
	jal ra,alef_taskmain
	ebreak
