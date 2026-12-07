; plain (IX+d) forms still run on the Z180
; expect: 0x5a
	.text
	ld ix,v
	ld l,(ix+1)
	halt
v:	.byte 0,0x5a
