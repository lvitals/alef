; ANA AC clear
; expect: 0x46
	.text
	ld a,0x01
	ld b,2
	and b
	push af
	pop hl
	halt
