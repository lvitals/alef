# libalef on a RISC-V machine with no operating system: no console, and
# the end of the program parks the hart.
.text
.globl __alef_putc
__alef_putc:
	jalr zero,ra,0

.globl __alef_exit
__alef_exit:
	jal zero,__alef_exit
