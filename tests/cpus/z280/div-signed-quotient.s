; DIV signed quotient
; expect: 0xf2
	.text
	ld hl,0xff9c
	ld c,7
	div hl,c
	ld l,a
	halt
