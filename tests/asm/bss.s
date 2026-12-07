; .bss occupies memory and defines symbols, but contributes no object payload.
; The three-byte prefix followed by .align 16 makes buf 16-byte aligned;
; marker must be exactly eight bytes after it, and both regions start zeroed.

.data
seed:
	.byte 1

.bss
	.zero 3
	.align 16
buf:
	.space 8
marker:
	.skip 1

.text
.globl main
main:
	mov rax, buf
	mov rbx, rax
	and rbx, 15
	mov rcx, [rax]
	add rbx, rcx
	mov rdx, marker
	sub rdx, rax
	add rbx, rdx
	mov rdi, rbx
	mov rax, 60
	syscall
