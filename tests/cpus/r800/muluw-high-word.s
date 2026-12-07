; MULUW high word
; expect: 4
	.text
	ld hl,1000
	ld bc,300
	muluw hl,bc
	ld l,e
	halt
