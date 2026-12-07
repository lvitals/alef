; .asciz/.string end each string with a NUL; .ascii takes a list
; (3 + 1 + 2 + 1 + 2 = 9 bytes before `end`, 'c' = 99)
; expect: 108
	.text
start:	ld hl,end-text
	ld a,(text+2)
	add a,l
	ld l,a
	halt
text:	.asciz "abc"
	.string "de"
	.ascii "f", "g"
end:
