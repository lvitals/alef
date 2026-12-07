; ED 54 runs as NEG on the Z80 (undocumented alias)
; expect: 0xfb
	.text
	ld a,5
	.byte 0xed,0x54
	ld l,a
	halt
