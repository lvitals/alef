; DIVU quotient
; expect: 0x8e
	.text
	ld hl,1000
	ld b,7
	divu hl,b
	ld l,a
	halt
