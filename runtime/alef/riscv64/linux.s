# libalef under Linux on RISC-V: write(1, &c, 1) for the console and
# exit(code) to end, as system calls (a7 = 64, 93).
.text
.globl __alef_putc
__alef_putc:
	addi sp,sp,-16
	sb sp,a0,0
	addi a0,zero,1
	addi a1,sp,0
	addi a2,zero,1
	addi a7,zero,64
	ecall
	addi sp,sp,16
	jalr zero,ra,0

.globl __alef_exit
__alef_exit:
	addi a7,zero,93
	ecall

# void __alef_heapinit(char **base, char **limit)     a0 = base, a1 = limit
# The heap is grown from the program break: brk(0) gives it, brk(it + 4
# MiB) extends it (a7 = 214).
.globl __alef_heapinit
__alef_heapinit:
	addi t1,a0,0
	addi t2,a1,0
	addi a0,zero,0
	addi a7,zero,214
	ecall
	sd t1,a0,0
	lui t0,1024
	add a0,a0,t0
	addi a7,zero,214
	ecall
	sd t2,a0,0
	jalr zero,ra,0
