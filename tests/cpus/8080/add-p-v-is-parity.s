; ADD P/V is parity
; expect: 0
	.text
	ld a,0x40
	add 0x40
	ld l,1
	jppe x
	ld l,0
x: halt
