; ED 77 is undefined on the eZ80: illegal instruction trap
; stop: Wrong opcode
	.text
	.byte 0xed,0x77
	halt
