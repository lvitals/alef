; LEA IY,IX+d
; expect: 5
	.text
	ld ix,0x1000
	lea iy,ix+5
	push iy
	pop hl
	halt
