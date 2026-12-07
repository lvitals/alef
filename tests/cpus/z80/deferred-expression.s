; expressions that wait for the layout: the size of a table (`. - table`),
; that size divided, a number minus a size, a value defined from another,
; used above their definitions - as an 8-bit and a 16-bit immediate, a
; displacement, a data byte and a data word; and another name for a
; label plus a constant
; expect: 42
	.text
start:	ld a,TLEN		; 8
	add a,NENT		; + 4
	ld hl,KEYS		; table+1: the high byte of its first word
	add a,(hl)		; + 5
	ld b,HALF
	add a,b			; + 3
	ld de,512-TLEN-0x1E	; 474 = 0x01DA
	add a,d			; + 1
	ld ix,table
	add a,(ix+TLEN-2)	; + 7, the low byte of the last word
	ld hl,btab+2
	add a,(hl)		; + 4
	ld hl,(wtab)
	add a,l			; + 9
	add a,NENT/4		; + 1
	ld l,a
	halt
btab:	.db TLEN, NENT*2, (tend-table)/2
wtab:	.dw TLEN+1, last
table:	.dw 0x0501, 2, 3, 7
tend:
TLEN = . - table
NENT = (. - table)/2
KEYS = table+1
last = tend-2
HALF = NENT/2+1
