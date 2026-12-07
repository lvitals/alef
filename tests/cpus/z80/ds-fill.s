; `.ds N, fill`: space filled with a byte, N a number or counted from the
; place
; expect: 42
	.text
start:	jp over			; a jr: two bytes
	.ds 4, 0x15
over:	ld a,(over-1)		; 0x15
	ld hl,pad-1
	add a,(hl)		; + 0x11
	add a,4
	ld l,a
	halt
	.ds 0x20-(.-start), 0x11
pad:	.db 0
