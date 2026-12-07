# Unix process entry (x86_64 SysV). The kernel leaves argc, argv[], envp[] and
# the auxiliary vector at the stack pointer. Hand them to
#   __libc_start_main(main, argc, argv, init, fini, ldso_dummy)
# on a 16-byte aligned stack; it sets up TLS/the thread pointer, stdio and
# environ, runs main and calls exit.
#
# A static PIE has no dynamic linker: first apply the linker's
# R_X86_64_RELATIVE table (__alef_rela_start..__alef_rela_end, each entry
# r_offset/r_info/r_addend) with the load bias, found by comparing where
# __alef_rela_base is with the link-time address it holds. Every other
# link leaves the range empty. Only rip-relative addressing and scratch
# registers, before anything else runs.
.text
.globl _start
_start:
	xor %ebp, %ebp
	lea __alef_rela_start(%rip), %r10
	lea __alef_rela_end(%rip), %r11
	cmp %r11, %r10
	jae 2f
	lea __alef_rela_base(%rip), %rcx
	sub (%rcx), %rcx
1:
	mov (%r10), %rdx
	add %rcx, %rdx
	mov 16(%r10), %rax
	add %rcx, %rax
	mov %rax, (%rdx)
	add $24, %r10
	cmp %r11, %r10
	jb 1b
2:
	mov %rsp, %rax
	mov (%rax), %rsi
	lea 8(%rax), %rdx
	and $-16, %rsp
	lea main(%rip), %rdi
	xor %ecx, %ecx
	xor %r8d, %r8d
	xor %r9d, %r9d
	call __libc_start_main
	hlt

# The linker synthesizes __init_array_start/end and
# __fini_array_start/end around collected Obj6 sections, and _DYNAMIC -
# the image's real .dynamic, whose address __init_tls compares with
# PT_DYNAMIC's to find where the image was loaded.
