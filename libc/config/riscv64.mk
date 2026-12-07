# LP64 data model (the widths of the Linux RV64 ABI). Values in
# {8,16,32,64} only, as libc/Makefile requires. The RISC-V products do not
# link a RISC-V build of alef/libc yet (book, Section 12.9).
LIBC_POINTER_BITS := 64
LIBC_SIZE_BITS := 64
LIBC_PTRDIFF_BITS := 64
LIBC_LONG_BITS := 64
LIBC_INT_BITS := 32
LIBC_SHORT_BITS := 16
LIBC_EXTRA_CPPFLAGS :=
LIBC_CFLAGS :=
LIBC_ARCH_SOURCES :=
