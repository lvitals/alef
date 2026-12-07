; `.` as an operand is the address of the instruction it is in, with or
; without a label of its own; a '.' character is not
; expect: 42
	.text
start:	jr .+4			; over the two halts
	halt
	halt
here:	ld hl,.
	ld de,here
	or a
	sbc hl,de		; 0
	ld a,'.'		; 46
	add a,l
	sub 4
	ld l,a
	halt
