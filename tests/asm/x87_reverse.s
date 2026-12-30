# AT&T's x87 subtractions and divisions whose destination is st(i) are the
# reverse of Intel's; the bytes below are GNU as's for the same lines.
.text
.globl main
main:
	lea code(%rip), %rsi
	lea want(%rip), %rdi
	mov $30, %ecx
1:	movb (%rsi), %al
	movb (%rdi), %dl
	cmp %dl, %al
	jne 2f
	add $1, %rsi
	add $1, %rdi
	sub $1, %ecx
	jne 1b
	mov $42, %edi
	jmp 3f
2:	mov $1, %edi
3:	mov $60, %eax
	syscall
code:
	fsub %st(0),%st(1)
	fsubr %st,%st(3)
	fsub %st(1),%st
	fmul %st,%st(1)
	fmul %st,%st(2)
	fsubrp
	fsubrp %st(1)
	fsubp %st,%st(4)
	fdivp
	fdivrp %st,%st(2)
	fdiv %st,%st(2)
	fdivr %st(2),%st
	faddp %st,%st(3)
	fxch %st(2)
	fld %st(7)
want:
	.byte 0xdc,0xe1, 0xdc,0xeb, 0xd8,0xe1, 0xdc,0xc9, 0xdc,0xca
	.byte 0xde,0xe9, 0xde,0xe9, 0xde,0xe4, 0xde,0xf1, 0xde,0xfa
	.byte 0xdc,0xf2, 0xd8,0xfa, 0xde,0xc3, 0xd9,0xca, 0xd9,0xc7
