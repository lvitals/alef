# AT&T syntax (source,dest; %reg; $imm; disp(base,index,scale)) through the
# same table-driven encoder: a lock cmpxchg on a stack slot, then exit(9).
# If the operand reversal, the lock prefix, the ModRM/SIB for (%rsp) or the
# cmpxchg opcode were wrong, the slot would not hold 9 (or the CPU would fault).
.globl main
main:
	push %rax
	mov $5, %eax
	mov %eax, (%rsp)
	mov $5, %eax
	mov $9, %ecx
	lock
	cmpxchg %ecx, (%rsp)
	mov (%rsp), %edi
	mov $60, %eax
	syscall
