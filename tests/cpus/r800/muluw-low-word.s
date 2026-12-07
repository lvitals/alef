; MULUW low word
; expect: 0xe0
	.text
	ld hl,1000
	ld bc,300
	muluw hl,bc
	halt
