; IX stops an 8080
; stop: Wrong opcode
	.text
	.byte 0xdd,0x21,0,0
	halt
