; a DD CB register copy (undocumented) traps on the z180
; stop: Wrong opcode
	.text
	ld ix,0x100
	.byte 0xdd,0xcb,0x01,0x00
	halt
