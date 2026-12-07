; Regression test for same-file PC-relative references across sections:
; (cb/cd - jmp/call/lea/mov-ripmem/movsd-ripmem) into a DIFFERENT
; section used to resolve as if the code/data gap were a fixed,
; already-known distance - true within .text, false across .text/
; .data (alef-ld hasn't placed sections yet at assemble time). Fixed
; in encode.c's TOK_REL case by also checking `s->section ==
; Obj6Code` before resolving locally, not just `s->defined`.
;
; Exercises three of the four RIP-relative-to-data forms in one file:
; `lea` (address-of), `mov reg64,ripmem` (dereference), `.quad`
; (data-section pointer slot) - `movsd ripmem` is the fourth, not
; exercised here (no float test fixture yet).
;
; Expected: exit(99).

.data
val:
	.byte 99, 0, 0, 0, 0, 0, 0, 0
slot:
	.quad val

.text
.globl main
main:
	lea rax, val
	mov rbx, [rax]

	mov rcx, [slot]
	mov rdx, [rcx]

	add rbx, rdx
	mov rdi, rbx
	sub rdi, 99

	mov rax, 60
	syscall
