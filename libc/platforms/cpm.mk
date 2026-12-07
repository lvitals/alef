# CP/M adaptation for Z80.  BDOS console/file services and CP/M startup code
# belong under platforms/cpm/, never in config/z80/ or portable sources.mk.
PLATFORM_ARCHES := z80
LIBC_PLATFORM_SOURCES :=
LIBC_PLATFORM_LIB := libcpm.a
LIBC_PLATFORM_CPPFLAGS := -D__ALEF_PLATFORM_CPM__=1
LIBC_EXTRA_CPPFLAGS += $(LIBC_PLATFORM_CPPFLAGS)
# no system calls: the internal headers that name them find empty ones;
# and nothing from the host's /usr/include
LIBC_EXTRA_CPPFLAGS += -Iplatforms/noos/include -nostdinc
# the rest of C99 over the platform's console, exit and allocator
LIBC_NOOS := 1
# fopen is excluded from the generic no-OS set because bare targets have
# no namespace.  CP/M supplies one through FCBs in noos/cpmfile.c.
LIBC_NOOS_SOURCES += stdio/fopen.c
