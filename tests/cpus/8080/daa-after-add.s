; DAA after ADD
; expect: 0x42
	.text
	ld a,0x15
	add 0x27
	daa
	ld l,a
	halt
