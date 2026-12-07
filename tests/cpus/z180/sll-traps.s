; SLL (undocumented) traps on the z180
; stop: Wrong opcode
	.text
	.byte 0xcb,0x30
	halt
