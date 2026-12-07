; Startup for layouts/z80-romload.mem: .data from its load image in
; ROM, .bss cleared, then main; its result ends the run (HALT, L).
; A .S file: it goes through the C preprocessor first.
#define STACK_TOP __stack
	.text
	ld sp,STACK_TOP
	ld hl,__data_end
	ld de,__data_start
	or a
	sbc hl,de
	ld b,h
	ld c,l
	ld hl,__data_load_start
	ld a,b
	or c
	jr z,nodata
	ldir
nodata:
	ld hl,__bss_end
	ld de,__bss_start
	or a
	sbc hl,de
	ld b,h
	ld c,l
	ld hl,__bss_start
clear:
	ld a,b
	or c
	jr z,run
	ld (hl),0
	inc hl
	dec bc
	jr clear
run:
	call main
	halt
