; LDIR copies BC bytes from (HL) to (DE)
; expect: 0x33
	.text
	ld hl,src
	ld de,dst
	ld bc,3
	ldir
	ld hl,dst
	inc hl
	inc hl
	ld l,(hl)
	halt
src:	.byte 0x11,0x22,0x33
dst:	.byte 0,0,0
