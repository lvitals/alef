; DIVU remainder
; expect: 6
	.text
	ld hl,1000
	ld b,7
	divu hl,b
	halt
