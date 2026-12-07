# ALEF_switch(void **ftsp, void *ttsp, void *stf) - the raw amd64
# stack/register switch primitive lib/rt's original alefasm.s (i386)
# provided per-architecture. See run.h's own doc comment for the
# full protocol this is one half of.
#
# Genuinely new here, not present in the i386 original: the i386 version
# saved only SP + a return address, relying on Plan9 8c having no
# callee-saved registers across a call. GCC/Clang callers (C99 target)
# expect SysV amd64's callee-saved set - RBX, RBP, R12-R15 - preserved
# across ANY call, including this one. RAX (stf, 3rd arg) is carried
# straight through as the return value, untouched, exactly as i386 did.
#
# ftsp/ttsp point at the *sp field slot* (not at a whole Task); a nil
# ftsp means "nothing to save" (bootstrapping the first switch).
	.text
	.globl	ALEF_switch
	.type	ALEF_switch, @function
	.align	16
ALEF_switch:
	movq	%rdx, %rax		# carry stf through untouched
	cmpq	%rsi, %rdi
	je	.Lswitch_done		# same slot in/out: true no-op
	testq	%rdi, %rdi
	jz	.Lswitch_nosave		# nil ftsp: nothing to save
	pushq	%rbx
	pushq	%rbp
	pushq	%r12
	pushq	%r13
	pushq	%r14
	pushq	%r15
	movq	%rsp, (%rdi)		# *ftsp = rsp
.Lswitch_nosave:
	movq	(%rsi), %rsp		# rsp = *ttsp
	popq	%r15
	popq	%r14
	popq	%r13
	popq	%r12
	popq	%rbp
	popq	%rbx
.Lswitch_done:
	ret
	.size	ALEF_switch, .-ALEF_switch

.section .note.GNU-stack,"",@progbits
