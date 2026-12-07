# alef/libc builder: one Makefile for every architecture and platform.
#
# ARCH selects the data model and the CPU headers (config/<arch>.mk,
# arch/<arch>/). PLATFORM selects the environment (bare, cpm, unix). The two
# are independent: a CPU is not an operating system, so z80-cpm and z80-bare
# share config/z80.mk and arch/z80/.
#
# Every LIBC_*_BITS width in config/<arch>.mk must be 8, 16, 32 or 64, with
# CHAR_BIT fixed at 8; size_t and ptrdiff_t must be as wide as a pointer.
# That covers 8-bit CPUs with 16-bit pointers (the Z80) as well as ILP32
# and LP64 models. The checks below refuse anything else.
#
# libc/ is this project's own C library, with musl as its reference design;
# it builds from this repository alone. What goes into each archive is
# listed in sources.mk (book, Chapter 12).
#
# Headers: every object is compiled against this library's own include tree
# (LIBC_CPPFLAGS), never the host's. bits/alltypes.h, bits/syscall.h (unix)
# and src/internal/version.h are generated into $(BUILD_DIR).
ARCH ?= x86_64
PLATFORM ?= bare
# The tools a build depends on besides its sources: a new compiler
# rebuilds every object (the top-level Makefile names alef-cc and alef-as)
LIBC_TOOLDEPS ?=
# The processor the code is generated for: ARCH by default; a processor of
# ARCH's family sharing its data model otherwise (ARCH=z80 LIBC_MARCH=8080)
LIBC_MARCH ?= $(ARCH)
ALEFC ?= ../build/alefc
ALEFAS ?= ../build/alef-as
AR ?= ar
RANLIB ?= ranlib
BUILD_DIR ?= ../build/libc/$(ARCH)-$(PLATFORM)

# Install sysroot. Default /usr/local; the top-level
# Makefile passes PREFIX= through (override with PREFIX=/opt/alef).
PREFIX ?= /usr/local
ifeq ($(strip $(PREFIX)),)
override PREFIX := /usr/local
endif
ALEFROOT := $(PREFIX)/lib/alef
includedir := $(ALEFROOT)/include
libdir := $(ALEFROOT)/lib
INSTALL ?= install

include sources.mk
include config/$(ARCH).mk
include platforms/$(PLATFORM).mk

ifneq ($(PLATFORM_ARCHES),)
ifeq ($(filter $(ARCH),$(PLATFORM_ARCHES)),)
$(error platform $(PLATFORM) supports ARCH in {$(PLATFORM_ARCHES)}, not $(ARCH))
endif
endif

LIBC_BYTE_BITS ?= 8
define check_width
ifeq ($$(filter $$($(1)),8 16 32 64),)
$$(error config/$$(ARCH).mk must set $(1) to 8, 16, 32, or 64)
endif
endef
$(foreach width,LIBC_POINTER_BITS LIBC_SIZE_BITS LIBC_PTRDIFF_BITS LIBC_SHORT_BITS LIBC_INT_BITS LIBC_LONG_BITS,$(eval $(call check_width,$(width))))
ifneq ($(LIBC_BYTE_BITS),8)
$(error the current C99 contract requires an 8-bit byte)
endif
ifneq ($(LIBC_SIZE_BITS),$(LIBC_POINTER_BITS))
$(error size_t must represent every object size: LIBC_SIZE_BITS must equal LIBC_POINTER_BITS)
endif
ifneq ($(LIBC_PTRDIFF_BITS),$(LIBC_POINTER_BITS))
$(error ptrdiff_t must match the pointer data model)
endif

# The library's own public and internal headers. config/<arch>.mk may APPEND via
# LIBC_EXTRA_CPPFLAGS / LIBC_CFLAGS; it must not replace this list with
# host glibc/musl -I paths.
LIBC_CPPFLAGS := \
	-Iarch/$(ARCH) \
	-Iarch/generic \
	-Isrc/include \
	-Isrc/internal \
	-I$(BUILD_DIR)/include \
	-I$(BUILD_DIR)/src/internal \
	-Iinclude \
	$(LIBC_EXTRA_CPPFLAGS)
LIBC_CFLAGS ?=

ALLTYPES := $(BUILD_DIR)/include/bits/alltypes.h
SYSCALLH := $(if $(LIBC_HAS_UNIX_SYSCALLS),$(BUILD_DIR)/include/bits/syscall.h)
VERSIONH := $(BUILD_DIR)/src/internal/version.h
GENH := $(ALLTYPES) $(SYSCALLH) $(VERSIONH)
CORE_OBJECTS := $(addprefix $(BUILD_DIR)/,$(LIBC_CORE_SOURCES:.c=.o))
ARCH_OBJECTS := $(addprefix $(BUILD_DIR)/arch/,$(LIBC_ARCH_SOURCES:.c=.o))
EXTENSION_OBJECTS := $(addprefix $(BUILD_DIR)/extension/,$(LIBC_EXTENSION_SOURCES:.c=.o) $(LIBC_EXTENSION_ASM_SOURCES:.s=.o))
CRT_OBJECTS := $(addprefix $(BUILD_DIR)/,$(LIBC_PLATFORM_CRT:.s=.o))
PLATFORM_OBJECTS := $(addprefix $(BUILD_DIR)/platform/,$(LIBC_PLATFORM_SOURCES:.c=.o))
# no operating system: the rest of C99 over the platform's hooks
NOOS_OBJECTS := $(if $(LIBC_NOOS),$(addprefix $(BUILD_DIR)/,$(LIBC_NOOS_SOURCES:.c=.o)) \
	$(patsubst platforms/noos/%.c,$(BUILD_DIR)/noos/%.o,$(wildcard platforms/noos/*.c)))
OBJECTS := $(CORE_OBJECTS) $(ARCH_OBJECTS) $(NOOS_OBJECTS)
LIB := $(BUILD_DIR)/libc.a
PLATFORM_LIB := $(if $(LIBC_PLATFORM_LIB),$(BUILD_DIR)/$(LIBC_PLATFORM_LIB))

.PHONY: all clean install install-headers install-libs uninstall
all: $(LIB) $(PLATFORM_LIB) $(CRT_OBJECTS)

# Object names each archive must contain (tests/run-libposix-test.sh).
.PHONY: print-lib-members
print-lib-members:
	@printf 'libc.a: %s\n' "$(notdir $(OBJECTS))"
	@printf 'libposix.a: %s\n' "$(notdir $(EXTENSION_OBJECTS) $(PLATFORM_OBJECTS))"
	@printf 'crt: %s\n' "$(notdir $(CRT_OBJECTS))"

$(ALLTYPES): arch/$(ARCH)/bits/alltypes.h.in include/alltypes.h.in tools/mkalltypes.sed
	@mkdir -p $(@D)
	sed -f tools/mkalltypes.sed arch/$(ARCH)/bits/alltypes.h.in include/alltypes.h.in > $@

# Generated headers: the system-call numbers (unix) and the version string.
$(BUILD_DIR)/include/bits/syscall.h: arch/$(ARCH)/bits/syscall.h.in
	@mkdir -p $(@D)
	cp $< $@
	sed -n -e s/__NR_/SYS_/p < $< >> $@

$(VERSIONH): VERSION
	@mkdir -p $(@D)
	printf '#define VERSION "%s"\n' "$$(cat VERSION)" > $@

$(LIB): $(OBJECTS)
	@mkdir -p $(@D)
	@rm -f $@
	$(AR) rc $@ $(OBJECTS)
	$(RANLIB) $@

$(PLATFORM_LIB): $(EXTENSION_OBJECTS) $(PLATFORM_OBJECTS)
	@mkdir -p $(@D)
	@rm -f $@
	$(AR) rc $@ $(EXTENSION_OBJECTS) $(PLATFORM_OBJECTS)
	$(RANLIB) $@

$(BUILD_DIR)/%.o: src/%.c $(GENH) $(LIBC_TOOLDEPS)
	@mkdir -p $(@D)
	$(ALEFC) -6 -march=$(LIBC_MARCH) $(LIBC_CPPFLAGS) $(LIBC_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/arch/%.o: config/$(ARCH)/%.c $(GENH) $(LIBC_TOOLDEPS)
	@mkdir -p $(@D)
	$(ALEFC) -6 -march=$(LIBC_MARCH) $(LIBC_CPPFLAGS) $(LIBC_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/extension/%.o: src/%.s $(LIBC_TOOLDEPS)
	@mkdir -p $(@D)
	$(ALEFAS) -march=$(LIBC_MARCH) -o $@ $<

$(BUILD_DIR)/%.o: platforms/$(PLATFORM)/%.s $(LIBC_TOOLDEPS)
	@mkdir -p $(@D)
	$(ALEFAS) -march=$(LIBC_MARCH) -o $@ $<

$(BUILD_DIR)/extension/%.o: src/%.c $(GENH) $(LIBC_TOOLDEPS)
	@mkdir -p $(@D)
	$(ALEFC) -6 -march=$(LIBC_MARCH) $(LIBC_CPPFLAGS) $(LIBC_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/noos/%.o: platforms/noos/%.c $(GENH) $(LIBC_TOOLDEPS)
	@mkdir -p $(@D)
	$(ALEFC) -6 -march=$(LIBC_MARCH) $(LIBC_CPPFLAGS) $(LIBC_CFLAGS) -c -o $@ $<

$(BUILD_DIR)/platform/%.o: platforms/$(PLATFORM)/%.c $(GENH) $(LIBC_TOOLDEPS)
	@mkdir -p $(@D)
	$(ALEFC) -6 -march=$(LIBC_MARCH) $(LIBC_CPPFLAGS) $(LIBC_CFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD_DIR)

# Bare installs only ISO C99 headers; Unix additionally installs sys/, arpa/,
# netinet/, etc.  Architecture bits are layered generic -> arch -> generated.
install-headers: $(ALLTYPES) $(SYSCALLH)
	$(INSTALL) -d $(DESTDIR)$(includedir)
	$(if $(LIBC_INSTALL_POSIX_HEADERS),cp -a include/. $(DESTDIR)$(includedir)/,for h in $(LIBC_C99_HEADERS); do $(INSTALL) -m644 include/$$h $(DESTDIR)$(includedir)/$$h; done)
	rm -f $(DESTDIR)$(includedir)/alltypes.h.in
	$(INSTALL) -d $(DESTDIR)$(includedir)/bits
	# generic first, arch overrides, generated wins
	-cp -a arch/generic/bits/. $(DESTDIR)$(includedir)/bits/
	-cp -a arch/$(ARCH)/bits/. $(DESTDIR)$(includedir)/bits/
	rm -f $(DESTDIR)$(includedir)/bits/*.in
	$(INSTALL) -m644 $(ALLTYPES) $(DESTDIR)$(includedir)/bits/alltypes.h
	$(if $(SYSCALLH),$(INSTALL) -m644 $(SYSCALLH) $(DESTDIR)$(includedir)/bits/syscall.h)

install-libs: $(LIB) $(PLATFORM_LIB) $(CRT_OBJECTS)
	$(INSTALL) -d $(DESTDIR)$(libdir)
	$(INSTALL) -m644 $(LIB) $(DESTDIR)$(libdir)/libc.a
	# Compatibility name for existing callers; new code uses libc.a.
	$(INSTALL) -m644 $(LIB) $(DESTDIR)$(libdir)/libalefc.a
	$(if $(PLATFORM_LIB),$(INSTALL) -m644 $(PLATFORM_LIB) $(DESTDIR)$(libdir)/$(notdir $(PLATFORM_LIB)))
	$(if $(CRT_OBJECTS),$(INSTALL) -m644 $(CRT_OBJECTS) $(DESTDIR)$(libdir)/)

install: install-headers install-libs

uninstall:
	rm -f $(DESTDIR)$(libdir)/libc.a $(DESTDIR)$(libdir)/libalefc.a
	$(if $(LIBC_PLATFORM_LIB),rm -f $(DESTDIR)$(libdir)/$(LIBC_PLATFORM_LIB))
	rm -rf $(DESTDIR)$(includedir)
