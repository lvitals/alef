; `.ds` with a size counted from the place itself: code kept at fixed
; offsets from a label, whatever the jumps before it shorten to
; expect: 42
	.text
start:	jp over			; shortened to a jr: two bytes, not three
	.ds 0x10-(.-start)
over:	ld hl,over-start	; 0x10
	ld a,l
	jp next
	.ds 0x30-(.-start)
next:	ld hl,next-start	; 0x30
	add a,l			; 0x40
	sub 0x16		; 42
	ld l,a
	halt
