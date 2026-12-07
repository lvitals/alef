; Closes the ALEAPC gap the table-driven toolchain's implementation found
; and the implementation fixed: `lea reg64,rel32` (RIP-relative ModRM, the new
; /rip=N token in the table-format contract/tab2c). Loads `target`'s own
; runtime address as a VALUE via lea, then calls through it (`call
; reg64`, already existing) - if the RIP-relative displacement were
; wrong, this jumps somewhere else entirely (crash or wrong exit code,
; not a subtly-wrong-but-plausible one), same "fails loud, not
; quiet" bar the rest of this project's own tests hold to.
;
; Expected: exit(7).

.globl main
main:
	lea rax, target
	call rax

target:
	mov rdi, 7
	mov rax, 60
	syscall
