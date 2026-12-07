; MULUB high byte
; expect: 2
	.text
	ld a,0xc8
	ld b,3
	mulub a,b
	ld l,h
	halt
