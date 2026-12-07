; SUB P/V is overflow
; expect: 1
	.text
	ld a,0x80
	sub 1
	ld l,1
	jppe x
	ld l,0
x: halt
