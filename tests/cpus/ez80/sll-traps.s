; SLL (undocumented) traps on the ez80
; stop: Wrong opcode
	.text
	.byte 0xcb,0x30
	halt
