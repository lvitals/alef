; ANA AC from bit 3
; expect: 0x56
	.text
	ld a,0x08
	ld b,0
	and b
	push af
	pop hl
	halt
