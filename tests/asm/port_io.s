# Port I/O (musl's <sys/io.h>) must assemble; it is never executed (ring 3
# would fault), so only the exit code of the untouched entry is checked.
.globl main
main:
	mov $0, %edi
	mov $60, %eax
	syscall
io_never_called:
	outb %al,%dx
	outw %ax,%dx
	outl %eax,%dx
	outb %al,$0x80
	outw %ax,$0x81
	outl %eax,$0x82
	inb %dx,%al
	inw %dx,%ax
	inl %dx,%eax
	inb $0x80,%al
	inw $0x81,%ax
	inl $0x82,%eax
	rep outsb
	rep insl
	xor %eax,%eax
	ret
