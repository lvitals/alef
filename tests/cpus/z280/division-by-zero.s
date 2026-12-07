; division by zero
; stop: Division by zero
	.text
	ld hl,5
	ld b,0
	divu hl,b
	halt
