; `name = .+N`: a label N bytes from the location - self-modifying code
; naming the operand byte of the next instruction
; expect: 7
	.text
start:	ld a,7
	ld (patch),a
patch = .+1
	ld b,0
	ld l,b
	halt
