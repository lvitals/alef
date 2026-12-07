; .org N, fill: the code goes on at offset N of the section, the gap
; filled with the byte
; expect: 170
	.text
	jp start
	.org 0x40, 0xAA
start:	ld a,(0x3F)
	ld l,a
	halt
