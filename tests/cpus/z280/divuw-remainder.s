; DIVUW remainder
; expect: 0x64
	.text
	ld de,1
	ld hl,0x86a0
	ld bc,300
	divuw dehl,bc
	ld l,e
	halt
