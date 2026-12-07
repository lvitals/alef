; .include "file": the lines of the file, found next to this source
; expect: 42
	.text
start:	ld a,(data)
	ld hl,data+1
	add a,(hl)
	ld l,a
	halt
data:
	.include "include-data.inc"
