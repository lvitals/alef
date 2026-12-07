; The distance of two labels is a constant address: slot lives at
; slot-start when the program starts at 0
; expect: 42
	.text
start:	jr go
	.ds 2
slot:	.db 0
go:	ld a,42
	ld (slot-start),a
	ld a,(slot)
	ld l,a
	halt
