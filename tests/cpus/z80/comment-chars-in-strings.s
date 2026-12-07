; ';' and '#' inside a string or a character constant are not comments
; expect: 59
	.text
start:	ld hl,text
	ld a,(hl)		; '#'
	cp '#'			# a comment
	jr nz,bad
	ld a,';'		; ';' the constant, then a comment
	ld l,a
	halt
bad:	ld l,0
	halt
text:	.asciz "#5; not a comment"
