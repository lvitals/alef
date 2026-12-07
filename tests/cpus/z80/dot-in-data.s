; `.` in .dw is the address of that word; a quoted dot stays the character
; expect: 42
	.text
start:	jr go
w:	.dw end-.
	.db '.'
go:	ld hl,(w)
	ld de,end-w
	or a
	sbc hl,de		; 0: the word is the distance from itself to end
	ld a,(w+2)
	add a,l
	sub 4			; 46 - 4
	ld l,a
	halt
end:
