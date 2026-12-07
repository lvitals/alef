; `name = symbol`: another name for the symbol, as .set - here one
; of this file (an external one is renamed in every reference)
; expect: 9
	.text
start:	ld a,(alias)
	ld l,a
	halt
alias = value
value:	.db 9
