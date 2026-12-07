; .phase/.dephase: code that runs at another address than the one it
; lies at - copied there and called. Its labels are that address: an
; absolute jump and call, a word read from its own data, a table of
; them; its relative jumps aim at the label's place
; expect: 42
	.text
start:	ld hl,image
	ld de,0x8000
	ld bc,image_end-image
	ldir
	ld hl,(table)		; boot
	ld de,boot
	or a
	sbc hl,de
	jr nz,bad
	call boot
	halt
bad:	ld l,0
	halt
table:	.dw boot
image:
	.phase 0x8000
boot:	ld hl,(val)
	ld a,l
	ld b,3
lp:	add a,b			; + 3 + 2 + 1
	djnz lp
	jp out
val:	.dw 36
out:	ld l,a
	ret
	.dephase
image_end:
