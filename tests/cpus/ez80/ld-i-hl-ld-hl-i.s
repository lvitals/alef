; LD I,HL / LD HL,I
; expect: 0x12
	.text
	ld hl,0x1234
	ldihl
	ld hl,0
	ldhli
	ld l,h
	halt
