; libalef context switch, Intel 8080. A function preserves only the frame
; pointer (__z80_fp, kept in memory: the 8080 has no IX), so a task's
; whole context is that word and its stack pointer.
;
;   void __alef_swtch(void **save, void *sp)
;     pushes __z80_fp, stores SP into *save, loads sp, pops __z80_fp:
;     returns into the other task where it last switched.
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
	ld hl,(__z80_fp)
	push hl
	ld hl,0
	add hl,sp
	ex de,hl
	ld (hl),e
	inc hl
	ld (hl),d
	ld h,b
	ld l,c
	ld sp,hl
	pop hl
	ld __z80_fp,hl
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

; The timer interrupt (RST 7, at 38H): the interrupted code's registers and
; the soft runtime's scratch cells are saved on its stack while
; __alef_preempt may run another task.
.globl __alef_isr
__alef_isr:
	push af
	push bc
	push de
	push hl
	ld hl,-24
	add hl,sp
	ld sp,hl
	ex de,hl
	ld hl,__z80_acc
	call __alef_isrcp
	ld hl,__z80_op
	call __alef_isrcp
	ld hl,__z80_tmp
	call __alef_isrcp
	call __alef_preempt
	ld hl,0
	add hl,sp
	ld de,__z80_acc
	call __alef_isrcp
	ld de,__z80_op
	call __alef_isrcp
	ld de,__z80_tmp
	call __alef_isrcp
	ld sp,hl
	pop hl
	pop de
	pop bc
	pop af
	ei
	ret

; 8 bytes from (HL) to (DE); both end past them
__alef_isrcp:
	ld b,8
__alef_isrcp1:
	ld a,(hl)
	stade
	inc hl
	inc de
	dec b
	jpnz __alef_isrcp1
	ret

; interrupts on
.globl __alef_eint
__alef_eint:
	ei
	ret
