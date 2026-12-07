; DIVUW DEHL,nn: quotient in HL
; expect: 0x4d
	.text
	ld de,1
	ld hl,0x86a0
	divuw dehl,300
	halt
