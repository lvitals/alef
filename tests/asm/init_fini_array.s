; Real payloads in both lifecycle arrays. The linker concatenates the
; sections, synthesizes their start/end symbols and patches each .quad.
; main verifies both lengths, calls all four entries, and exits with
; 10+20+3+4 = 37.

.section .init_array,"aw"
.p2align 3
	.quad init_one
	.quad init_two

.section .fini_array,"aw"
.p2align 3
	.quad fini_one
	.quad fini_two

.text
init_one:
	mov rax, 10
	ret
init_two:
	mov rax, 20
	ret
fini_one:
	mov rax, 3
	ret
fini_two:
	mov rax, 4
	ret

.globl main
main:
	lea rbx, __init_array_start
	lea rcx, __init_array_end
	sub rcx, rbx
	cmp rcx, 16
	jne bad
	mov rax, [rbx]
	call rax
	mov r12, rax
	mov rax, [rbx+8]
	call rax
	add r12, rax

	lea rbx, __fini_array_start
	lea rcx, __fini_array_end
	sub rcx, rbx
	cmp rcx, 16
	jne bad
	mov rax, [rbx]
	call rax
	add r12, rax
	mov rax, [rbx+8]
	call rax
	add r12, rax

	mov rdi, r12
	mov rax, 60
	syscall
bad:
	mov rdi, 99
	mov rax, 60
	syscall
