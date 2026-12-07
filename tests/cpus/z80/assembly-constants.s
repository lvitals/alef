; Assembly-time constants: `NAME = expr`, `.equ NAME, expr` and `.set
; NAME, expr` with a constant value (a symbol stays an alias)
; expect: 42
	.text
SIX = 6
	.equ SEVEN, SIX+1
	.set TOTAL, SIX*SEVEN
	.set entry, start
	jp entry
start:	ld l,TOTAL
	halt
