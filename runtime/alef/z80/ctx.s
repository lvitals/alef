; libalef context switch, Z80 (and the processors descending from it): a
; function preserves only IX, its frame pointer, so a task's whole
; context is IX and its stack pointer.
;
;   void __alef_swtch(void **save, void *sp)
;     pushes IX, stores SP into *save, loads sp, pops IX: returns into
;     the other task where it last switched.
;   void *__alef_stackinit(char *top)
;     a new stack whose first switch returns into __alef_start.
.text
.globl __alef_swtch
__alef_swtch:
	ld hl,2
	add hl,sp
	ld e,(hl)
	inc hl
	ld d,(hl)
	inc hl
	ld c,(hl)
	inc hl
	ld b,(hl)
	push ix
	ld hl,0
	add hl,sp
	ex de,hl
	ld (hl),e
	inc hl
	ld (hl),d
	ld h,b
	ld l,c
	ld sp,hl
	pop ix
	ret

.globl __alef_stackinit
__alef_stackinit:
	ld hl,2
	add hl,sp
	ld e,(hl)
	inc hl
	ld d,(hl)
	ex de,hl
	ld de,__alef_start
	dec hl
	ld (hl),d
	dec hl
	ld (hl),e
	dec hl
	ld (hl),0
	dec hl
	ld (hl),0
	ret

__alef_start:
	call alef_taskmain
	halt

; The runtime's critical section (rt.h): one instruction each to enter
; and to leave; leaving the outermost runs a preemption that came inside.
.globl __alef_csenter
__alef_csenter:
	ld hl,__alef_csdepth
	inc (hl)
	ret

.globl __alef_csleave
__alef_csleave:
	ld hl,__alef_csdepth
	dec (hl)
	retnz
	ld hl,__alef_pending
	ld a,(hl)
	or a
	retz
	jp __alef_pendrun

; The timer interrupt (RST 38H, interrupt mode 1): the interrupted code's
; registers - the alternate set too (rtsoft_frame.s keeps registers there)
; - and the soft runtime's scratch cells are saved on its stack while
; __alef_preempt may run another task.
.globl __alef_isr
__alef_isr:
	push af
	push bc
	push de
	push hl
	exx
	push bc
	push de
	push hl
	exx
	push ix
	push iy
	ld hl,-24
	add hl,sp
	ld sp,hl
	ex de,hl
	ld hl,__z80_acc
	ld bc,8
	ldir
	ld hl,__z80_op
	ld bc,8
	ldir
	ld hl,__z80_tmp
	ld bc,8
	ldir
	call __alef_preempt
	ld hl,0
	add hl,sp
	ld de,__z80_acc
	ld bc,8
	ldir
	ld de,__z80_op
	ld bc,8
	ldir
	ld de,__z80_tmp
	ld bc,8
	ldir
	ld sp,hl
	pop iy
	pop ix
	exx
	pop hl
	pop de
	pop bc
	exx
	pop hl
	pop de
	pop bc
	pop af
	ei
	reti

; interrupt mode 1 (RST 38H), interrupts on
.globl __alef_eint
__alef_eint:
	im1
	ei
	ret
