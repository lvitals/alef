; DIV signed remainder
; expect: 0xfe
	.text
	ld hl,0xff9c
	ld c,7
	div hl,c
	halt
