; LD (IY+d),IX
; expect: 0x88
	.text
	ld iy,v
	ld ix,0x7788
	ld (iy+1),ix
	ld de,(iy+1)
	ld l,e
	halt
v: .byte 0,0,0
