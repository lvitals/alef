; Z280: subw-imm
; expect: 0x12
	.text
	ld hl,0x1234
	subw hl,0x0034
	ld l,h
	halt
