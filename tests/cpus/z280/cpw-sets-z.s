; Z280: cpw-sets-z
; expect: 1
	.text
	ld hl,0x1234
	cpw hl,0x1234
	ld l,1
	jpz x
	ld l,0
x: halt
