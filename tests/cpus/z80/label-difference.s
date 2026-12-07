; The distance of two labels of this file (`a-b`), known once the
; section is laid out (after the relaxation of the jumps): in an
; instruction and in .db (14 + 2 + 14)
; expect: 30
	.text
start:	ld a,end-start
	jp go
data:	.db go-data, end-start
go:	ld hl,data
	add a,(hl)
	inc hl
	add a,(hl)
	ld l,a
	halt
end:
