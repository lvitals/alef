; DJNZ counts B down to zero
; expect: 5
	.text
	ld b,5
	ld l,0
x:	inc l
	djnz x
	halt
