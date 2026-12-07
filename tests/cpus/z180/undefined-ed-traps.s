; ED 54 (a NEG alias on the Z80) is undefined here: TRAP
; stop: Wrong opcode
	.text
	.byte 0xed,0x54
	halt
