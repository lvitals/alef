; IXH/IXL: documented on the R800
; expect: 0x34
	.text
	ld ix,0x1234
	ld a,ixl
	ld l,a
	halt
