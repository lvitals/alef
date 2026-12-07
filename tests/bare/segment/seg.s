; linked in a SEGMENT: offset 0x100 of the image, run at 0x9000
	.text
	.globl segfn
segfn:
	ld hl,msg
	ret
	.section .rodata
msg:
	.db 0x5A
