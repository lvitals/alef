; LD rr,(IX+d)
; expect: 0x22
	.text
	ld ix,v
	ld bc,(ix+1)
	ld l,b
	halt
v: .byte 0,0x11,0x22
