; LD IX,(IX+d)
; expect: 0x9a
	.text
	ld ix,v
	ld ix,(ix+0)
	push ix
	pop hl
	halt
v: .byte 0x9a,0
