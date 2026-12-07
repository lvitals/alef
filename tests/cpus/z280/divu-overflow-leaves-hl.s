; DIVU overflow leaves HL
; expect: 0xe8
	.text
	ld hl,1000
	ld b,2
	divu hl,b
	halt
