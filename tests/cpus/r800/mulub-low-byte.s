; MULUB low byte
; expect: 0x58
	.text
	ld a,0xc8
	ld b,3
	mulub a,b
	halt
