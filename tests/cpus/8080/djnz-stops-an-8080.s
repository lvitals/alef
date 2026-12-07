; DJNZ stops an 8080
; stop: Wrong opcode
	.text
	.byte 0x10,0xfe
	halt
