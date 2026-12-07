; MLT low byte
; expect: 0x84
	.text
	ld bc,0x0c0b
	mlt bc
	ld l,c
	halt
