# getcontext / setcontext / swapcontext for x86_64 (musl has none; the
# Alef runtime's task scheduler needs them). ucontext_t layout from
# arch/x86_64/bits/signal.h, the same as glibc's:
#	8 uc_link, 16 uc_stack, 40 uc_mcontext.gregs[]:
#	R8 40, R9 48, R12 72, R13 80, R14 88, R15 96, RDI 104, RSI 112,
#	RBP 120, RBX 128, RDX 136, RCX 152, RSP 160, RIP 168;
#	424 __fpregs_mem (x87 control word at +0, MXCSR at +24).
# The callee-saved registers, the stack and the resume address are the
# context, plus the argument registers makecontext() fills in, the x87
# control word and MXCSR. The signal mask is not switched: every task
# of a thread shares it.
.global getcontext
.type getcontext,@function
getcontext:
	mov %rbx,128(%rdi)
	mov %rbp,120(%rdi)
	mov %r12,72(%rdi)
	mov %r13,80(%rdi)
	mov %r14,88(%rdi)
	mov %r15,96(%rdi)
	lea 8(%rsp),%rdx
	mov %rdx,160(%rdi)
	mov (%rsp),%rdx
	mov %rdx,168(%rdi)
	fnstcw 424(%rdi)
	stmxcsr 448(%rdi)
	xor %eax,%eax
	ret

.global setcontext
.type setcontext,@function
setcontext:
	fldcw 424(%rdi)
	ldmxcsr 448(%rdi)
	mov 128(%rdi),%rbx
	mov 120(%rdi),%rbp
	mov 72(%rdi),%r12
	mov 80(%rdi),%r13
	mov 88(%rdi),%r14
	mov 96(%rdi),%r15
	mov 160(%rdi),%rsp
	mov 112(%rdi),%rsi
	mov 136(%rdi),%rdx
	mov 152(%rdi),%rcx
	mov 40(%rdi),%r8
	mov 48(%rdi),%r9
	# alef-as has pushq mem / jmp reg, not bare `push mem`+ret
	mov 168(%rdi),%r11
	mov 104(%rdi),%rdi
	xor %eax,%eax
	jmp *%r11

.global swapcontext
.type swapcontext,@function
swapcontext:
	mov %rbx,128(%rdi)
	mov %rbp,120(%rdi)
	mov %r12,72(%rdi)
	mov %r13,80(%rdi)
	mov %r14,88(%rdi)
	mov %r15,96(%rdi)
	lea 8(%rsp),%rdx
	mov %rdx,160(%rdi)
	mov (%rsp),%rdx
	mov %rdx,168(%rdi)
	fnstcw 424(%rdi)
	stmxcsr 448(%rdi)
	mov %rsi,%rdi
	jmp setcontext

# Where a makecontext() function returns to: %rbx holds uc_link
# (makecontext() put it there); nil ends the thread's process.
.global __alef_ctx_start
.type __alef_ctx_start,@function
__alef_ctx_start:
	mov %rbx,%rdi
	test %rdi,%rdi
	jz __alef_ctx_exit
	call setcontext
__alef_ctx_exit:
	xor %edi,%edi
	call exit
