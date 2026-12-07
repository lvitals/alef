; DIVUW quotient
; expect: 0x4d
	.text
	ld de,1
	ld hl,0x86a0
	ld bc,300
	divuw dehl,bc
	halt
