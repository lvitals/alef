; P/V is overflow
; expect: 1
	.text
	ld a,0x7f
	inc a
	ld l,1
	jppe x
	ld l,0
x: halt
