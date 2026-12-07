; MULTW sign extension
; expect: 0xff
	.text
	ld hl,0xfffe
	ld bc,1000
	multw hl,bc
	ld l,e
	halt
