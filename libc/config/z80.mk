# Z80 data model, shared by the whole Z80 family (8080, Z80, Z180, eZ80,
# R800, Z280) and independent of whether the platform is CP/M or bare
# metal. It matches the compiler's (target/target_info.c, the 16-bit model):
# pointer and int 16-bit, long 32-bit, long long 64-bit, CHAR_BIT 8.
# The top-level build stages these headers for every Z80-family product
# (build/targets/<product>/include).
LIBC_POINTER_BITS := 16
LIBC_SIZE_BITS := 16
LIBC_PTRDIFF_BITS := 16
LIBC_LONG_BITS := 32
LIBC_INT_BITS := 16
LIBC_SHORT_BITS := 16
LIBC_EXTRA_CPPFLAGS :=
# printf's floating point (fmt_fp.c) only when a program passes a float
# to a variadic function (the Z80 code generator refers to
# __libc_fltused), scanf's (scanf_fp.c) only when it passes a pointer to
# one (__libc_fltscan), and %m's messages only when strerror.c is linked
LIBC_CFLAGS := -D__ALEF_STDIO_ON_DEMAND=1
LIBC_ARCH_SOURCES :=
# Bare, libalef's platform files (runtime/alef/<cpu>/bare.s) give the
# C library its console, exit and heap: the rest of C99 is built there too
LIBC_NOOS_ON_BARE := 1
