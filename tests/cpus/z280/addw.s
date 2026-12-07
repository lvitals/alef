; Z280: addw
; expect: 0x13
	.text
	ld hl,0x1234
	ld bc,0x0100
	addw hl,bc
	ld l,h
	halt
