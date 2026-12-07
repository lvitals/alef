; MULTU unsigned
; expect: 4
	.text
	ld a,0xfd
	ld b,5
	multu a,b
	ld l,h
	halt
