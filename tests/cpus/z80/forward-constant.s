; a constant used above its definition (`NAME = expr`, `.equ`), as
; a data word, a byte, an immediate, an address and a displacement
; expect: 42
	.text
start:	ld hl,(table)
	ld bc,FOO
	or a
	sbc hl,bc
	jr nz,bad
	ld ix,table-BAR
	ld a,(ix+BAR+2)
	add a,BAR
	ld l,a
	halt
bad:	ld l,0
	halt
table:	.dw FOO
	.db BAZ-BAR
FOO = ((0xf056) - 0xF000 + BASE)
BAR = 7
.equ BASE, 0xC100
BAZ = 42
