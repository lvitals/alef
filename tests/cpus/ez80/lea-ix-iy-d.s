; LEA IX,IY+d
; expect: 7
	.text
	ld iy,0x1000
	lea ix,iy+7
	push ix
	pop hl
	halt
