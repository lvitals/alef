; the implementation acceptance test (the table-driven toolchain): a .s file
; assembled through alef-as that exercises everything this fase added
; to encode.c/parse.c that wasn't there before -
;   - .data / .byte / .ascii (global data, a string literal)
;   - .globl (main must be exported for alef-ld to find as entry point -
;     the OLD v1 default of "every label is global" is gone)
;   - SIB addressing through an EXTENDED register (r12) and through rsp
;     itself (both previously refused with "not supported yet")
;   - the new `mov reg64,imm64` form (RelAbs64) loading a DATA symbol's
;     own absolute address - the real "movabs" idiom
;
; nums is a single 8-byte value (42) spelled as 8 `.byte` entries, not
; 4 unrelated ones - this table has no sub-8-byte load, so the natural
; SIB-through-r12 exercise is one qword read, not byte-at-a-time
; arithmetic.
;
; Expected: exit(57) - 42 (loaded via [r12+0]) + 15 (pushed then read
; back via [rsp+0]). msg is written to stdout via a real write(2)
; syscall as visual proof the .ascii data landed correctly, but its
; own return value is deliberately NOT folded into the exit code, so
; the exit status stays a pure function of the two SIB loads.

.data
msg:
	.ascii "Hi!\n"
nums:
	.byte 42, 0, 0, 0, 0, 0, 0, 0

.text
.globl main
main:
	mov r12, nums
	mov rax, [r12+0]

	mov rbx, 15
	push rbx
	mov rdx, [rsp+0]

	add rax, rdx
	mov r13, rax

	mov rdi, 1
	mov rsi, msg
	mov rdx, 4
	mov rax, 1
	syscall

	mov rdi, r13
	mov rax, 60
	syscall
