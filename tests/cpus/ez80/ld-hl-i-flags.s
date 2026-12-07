; LD HL,I sets Z when I is 0
; expect: 1
	.text
	ld hl,0
	ldihl
	ld hl,7
	ldhli
	ld l,1
	jpz x
	ld l,0
x:	halt
