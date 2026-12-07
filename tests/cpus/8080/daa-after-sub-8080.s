; DAA after SUB (8080)
; expect: 0x33
	.text
	ld a,0x42
	sub 0x15
	daa
	ld l,a
	halt
