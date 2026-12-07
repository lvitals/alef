; `(ix+a-b)`: a displacement that is the distance of two labels of
; this file - a field addressed from another one
; expect: 42
	.text
start:	ld ix,first
	ld a,(ix+second-first)
	ld (ix+third-first+1),a
	ld a,(third+1)
	ld l,a
	halt
	.data
first:	.db 0, 0
second:	.db 42
third:	.db 0, 0
