; DAA after SUB (Z80)
; expect: 0x27
	.text
	ld a,0x42
	sub 0x15
	daa
	ld l,a
	halt
