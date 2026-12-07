; PEA
; expect: 0x12
	.text
	ld iy,0x2010
	pea iy+2
	pop hl
	halt
