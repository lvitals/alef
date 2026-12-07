# LP64 data model (64-bit pointers). Values ∈ {8,16,32,64} only —
# libc/Makefile rejects anything else. Describes the C ABI, not merely
# the largest register the ISA exposes.
LIBC_POINTER_BITS := 64
LIBC_SIZE_BITS := 64
LIBC_PTRDIFF_BITS := 64
LIBC_LONG_BITS := 64
LIBC_INT_BITS := 32
LIBC_SHORT_BITS := 16
LIBC_EXTRA_CPPFLAGS :=
# -fPIE: one libc.a for fixed-address, PIE and static-PIE programs.
LIBC_CFLAGS := -fPIE
LIBC_ARCH_SOURCES :=
