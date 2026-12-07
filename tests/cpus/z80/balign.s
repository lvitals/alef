; .balign pads .text up to the boundary and no further, fill byte included
; expect: 42
	.text
start:	jr go
	.balign 4		; two bytes of padding
	.db 1, 2, 3, 4
	.balign 4		; already there: nothing
mid:	.db 42
	.db 1
	.balign 16, 0xFF
end:
go:	ld hl,end-start		; 16: the second .balign added nothing
	ld a,l
	cp 16
	jr nz,bad
	ld a,(mid)
	cp 42
	jr nz,bad
	ld a,(end-1)		; the fill
	cp 0xFF
	jr nz,bad
	ld l,42
	halt
bad:	ld l,0
	halt
