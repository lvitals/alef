; MULTUW HL,nn: the FD ED immediate form
; expect: 0x04
	.text
	ld hl,1000
	multuw hl,300
	ld l,e
	halt
