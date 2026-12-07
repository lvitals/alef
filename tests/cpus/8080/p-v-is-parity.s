; P/V is parity
; expect: 0
	.text
	ld a,0x7f
	inc a
	ld l,1
	jppe x
	ld l,0
x: halt
