; ED ED is DIVU HL,L
; expect: 0x38
	.text
	ld hl,356
	divu hl,l
	halt
