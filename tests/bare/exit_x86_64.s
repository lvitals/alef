.text
.globl bare_exit
bare_exit:
	mov rax,60
	syscall
