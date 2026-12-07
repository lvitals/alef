# The other side of psabi_ext.l: no ABI logic, only raw registers.
#
#   lint rv_raw(any x)          a0 as it arrived, all 64 bits (also
#                               rv_rawb, rv_raws, rv_rawus)
#   lint rv_raw8(..., any h)    a7, the last register argument
#   lint rv_raw9(..., any i)    the first stack argument (0(sp))
#   uint rv_retu(void)          0x80000001 the way the psABI returns it
#   lint rv_call(void *f, lint x)  f(x), its a0 as it came back
.text
.globl rv_raw
.globl rv_rawb
.globl rv_raws
.globl rv_rawus
rv_raw:
rv_rawb:
rv_raws:
rv_rawus:
	jalr zero,ra,0

.globl rv_raw8
rv_raw8:
	addi a0,a7,0
	jalr zero,ra,0

.globl rv_raw9
rv_raw9:
	ld a0,sp,0
	jalr zero,ra,0

.globl rv_retu
rv_retu:
	lui a0,524288
	addi a0,a0,1
	jalr zero,ra,0

.globl rv_call
rv_call:
	addi sp,sp,-16
	sd sp,ra,0
	addi t0,a0,0
	addi a0,a1,0
	jalr ra,t0,0
	ld ra,sp,0
	addi sp,sp,16
	jalr zero,ra,0
