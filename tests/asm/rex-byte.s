# Byte-register REX cases for the table-driven assembler. The same
# encodings are asserted byte-for-byte in tests/unit/test_six.c's six_encode()
# tests: no REX for AL/BL, neutral REX for DIL, and REX.R for R8B.
.globl main
main:
	mov $42, %al
	mov %al, %bl
	cmp %al, %bl
	mov %bl, %dil
	mov %dil, %r8b
	movzx %r8b, %r8d
	mov $60, %eax
	mov $42, %edi
	syscall
