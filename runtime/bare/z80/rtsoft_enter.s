; Z80 soft runtime (and the processors descending from the Z80): a
; function's IX frame made and dropped by calls, for the code generator.
;
;	ld hl,-n		; the locals' bytes
;	call __z80_enter	; or, with none, call __z80_enter0
;
;	call __z80_enterb	; n from 1 to 255, in the byte after the call
;	.byte n
;	...
;	jp __z80_leave
;
; __z80_enter: IX saved and pointed at it, SP below the n bytes; DE and
; HL are lost. __z80_leave: SP back to IX, IX restored, return to the
; function's caller with HL as it was.

.text
.globl __z80_enter0
.globl __z80_enter
.globl __z80_enterb
.globl __z80_leave
__z80_enterb:
	pop de
	ld a,(de)
	inc de
	push ix
	ld ix,0
	add ix,sp
	neg
	ld l,a
	ld h,0xff
	add hl,sp
	ld sp,hl
	ex de,hl
	jp (hl)
__z80_enter0:
	ld hl,0
__z80_enter:
	pop de
	push ix
	ld ix,0
	add ix,sp
	add hl,sp
	ld sp,hl
	ex de,hl
	jp (hl)
__z80_leave:
	ld sp,ix
	pop ix
	ret
