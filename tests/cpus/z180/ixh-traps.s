; IXH (undocumented on the Z180) traps
; stop: Wrong opcode
	.text
	.byte 0xdd,0x26,0x12
	halt
