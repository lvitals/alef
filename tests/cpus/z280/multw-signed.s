; MULTW signed
; expect: 0x30
	.text
	ld hl,0xfffe
	ld bc,1000
	multw hl,bc
	halt
