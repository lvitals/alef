; MLT high byte
; expect: 2
	.text
	ld de,0x2010
	mlt de
	ld l,d
	halt
