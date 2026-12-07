; IXH/IXL (undocumented on the Z80)
; expect: 0x34
	.text
	ld ix,0x1234
	ld a,ixl
	ld l,a
	halt
