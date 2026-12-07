; SLL (undocumented): shift left, bit 0 becomes 1
; expect: 0x03
	.text
	ld l,0x81
	sll l
	halt
