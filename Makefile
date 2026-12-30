# Directory layout — the single source of truth for where things live.
# New ported files under $(SRCDIR) with a matching $(UNITDIR)/test_<name>.c
# are picked up automatically; nothing else in this file needs editing.
SRCDIR      := alef-cc
INCDIR      := include
TESTDIR     := tests
# Unit tests of the toolchain's own C code: tests/unit/test_<name>.c
UNITDIR     := $(TESTDIR)/unit
BUILDDIR    := build
SYSTEM_INCLUDE ?=
SYSTEM_INCLUDE_ARG := $(if $(SYSTEM_INCLUDE),$(SYSTEM_INCLUDE))

# Host-tool rules live in the include below; keep `all` as the default
# goal (otherwise the first $(TOOLSBUILD) directory rule would win).
.DEFAULT_GOAL := all
include tools/testrun/Makefile.inc

# Alef's own host runtime (libalef/rt/): Plan9-port libalefrt for
# the self-hosted compiler, laid out by OS × arch:
# common/ + posix/ + posix/<arch>/. Adapted from
# anton2920/alef-plan9port — see include/compat/LICENSE-plan9port.
# Looser warning set: adapted layer, not held to -Wshadow/
# -Wstrict-prototypes/coverage.
RUNTIMEDIR      := libalef/rt
RUNTIMEINCDIR   := $(INCDIR)/compat
RUNTIMEBUILDDIR := $(BUILDDIR)/runtime
RUNTIMECOMMON   := $(RUNTIMEDIR)/common
RUNTIMEPOSIX    := $(RUNTIMEDIR)/posix
# Two real duplicate-DEFINITION conflicts inside the vendored fmt/
# library itself, both confirmed by the `-fPIC`/`-shared` sibling build
# below (RUNTIMESOLIB) failing outright with "multiple definition" -
# `ar`'s own per-archive-member lazy symbol resolution had silently
# tolerated both for the plain static $(RUNTIMELIB) all along, picking
# whichever object a real link happened to need first and never even
# looking at the other:
#   - $(RUNTIMECOMMON)/fmt/_exits.c is a byte-for-byte duplicate of
#     $(RUNTIMEPOSIX)/_exits.c (confirmed: diff -q reports no difference) -
#     excluding the copy nested under fmt/ leaves the identical real
#     definition still compiled from its other location.
#   - $(RUNTIMECOMMON)/fmt/fmtlock.c is the ORIGINAL vendored fmt library's
#     own `__fmtlock`/`__fmtunlock` (a real no-op, no actual
#     synchronization at all); $(RUNTIMEPOSIX)/fmtlock2.c is this port's
#     own REAL replacement (a genuine `Lock`) - needed since this
#     runtime is pthread-based, unlike vendored fmt's own single-
#     threaded assumption. Excluding the superseded original.
RUNTIMESRCS     := $(filter-out $(RUNTIMEPOSIX)/atexit_glibc.c $(RUNTIMECOMMON)/fmt/_exits.c $(RUNTIMECOMMON)/fmt/fmtlock.c,$(wildcard $(RUNTIMEPOSIX)/*.c $(RUNTIMECOMMON)/fmt/*.c $(RUNTIMECOMMON)/utf/*.c $(RUNTIMECOMMON)/bio/*.c $(RUNTIMEPOSIX)/alef/*.c))
RUNTIMEOBJS     := $(addprefix $(RUNTIMEBUILDDIR)/,$(notdir $(RUNTIMESRCS:.c=.o)))
RUNTIMELIB      := $(BUILDDIR)/libalefrt.a
RUNTIMECFLAGS   := -std=c99 -pedantic -Wall -Wextra -I$(RUNTIMEINCDIR) -I$(RUNTIMECOMMON)
# Native (obj6) archive of the same runtime, built by alefc -6 against
# alef/libc (H1): linked by `alefc -6 -static` once H3 wires the driver.
# Drop atomic.c / int128.c — libc already provides __alef_atomic_* /
# __alef_int128_*. Building the host copies with alefc lowers their
# __atomic_* builtins back into those entry points (infinite recursion).
RUNTIME6BUILDDIR := $(BUILDDIR)/runtime6
RUNTIME6SRCS    := $(filter-out $(RUNTIMEPOSIX)/alef/atomic.c $(RUNTIMEPOSIX)/alef/int128.c,$(RUNTIMESRCS))
RUNTIME6OBJS    := $(addprefix $(RUNTIME6BUILDDIR)/,$(notdir $(RUNTIME6SRCS:.c=.o)))
RUNTIMELIB6     := $(BUILDDIR)/libalefrt6.a
LIBCUNIXDIR     := $(BUILDDIR)/libc/$(or $(LIBCARCH),x86_64)-unix
RUNTIME6FLAGS   := -I$(RUNTIMEINCDIR) -I$(RUNTIMECOMMON) \
	-Ilibc/arch/$(or $(LIBCARCH),x86_64) -Ilibc/arch/generic \
	-I$(LIBCUNIXDIR)/include -Ilibc/include \
	-D_GNU_SOURCE -DALEFC_SELFHOST -DALEFC_SYSTEM_TYPES

# The same runtime as a shared object, libalefrt.so, which every
# dynamically linked native program (and the self-hosted compiler) loads:
# built by alefc itself (-fPIC, against the host libc's headers, like any
# program alefc compiles) and linked by alef-ld -shared. atomic.c is
# swapped for the Alef libc's own __alef_atomic_* (alef_atomic.c, inline
# assembly): atomic.c implements them with __atomic_* builtins, which
# alefc lowers right back into __alef_atomic_* calls - infinite recursion
# (the same reason $(RUNTIME6SRCS) drops it). fmt/main.c stays out too: it
# is start-up code - the `main` that calls a Plan 9 style program's
# p9main (compat libc.h's `#define main p9main`) - which a program links
# itself when it needs it ($(SELF_STARTOBJ)), not something every
# program loading the library should carry an unresolved p9main for.
RUNTIMEPICBUILDDIR := $(BUILDDIR)/runtime-pic
RUNTIMEPICSRCS  := $(filter-out $(RUNTIMEPOSIX)/alef/atomic.c $(RUNTIMECOMMON)/fmt/main.c,$(RUNTIMESRCS)) \
	$(RUNTIMEPOSIX)/atexit_glibc.c
RUNTIMEPICOBJS  := $(addprefix $(RUNTIMEPICBUILDDIR)/,$(notdir $(RUNTIMEPICSRCS:.c=.o))) \
	$(RUNTIMEPICBUILDDIR)/alef_atomic.o
RUNTIMEPICFLAGS := -fPIC -std=c99 -I$(RUNTIMEINCDIR) -I$(RUNTIMECOMMON)
RUNTIMESOLIB    := $(BUILDDIR)/libalefrt.so

CC       ?= gcc
# make's built-in YACC is plain `yacc`, which may be bison in POSIX mode (it warns
# about %expect); use bison itself unless the caller chose a parser generator.
ifeq ($(origin YACC),default)
YACC     := bison
endif
CSTD     := -std=c99 -pedantic
WARN     := -Wall -Wextra -Wshadow -Wstrict-prototypes -Wmissing-prototypes
CPPFLAGS := -I$(INCDIR) -I$(RUNTIMEINCDIR) -I$(SRCDIR) -I$(SRCDIR)/frontend -I$(BUILDDIR) -Iisa
COVFLAGS := --coverage -fprofile-arcs -ftest-coverage -O0 -g
LDLIBS   := -lm $(RUNTIMELIB)

# Tools that `install` ships and every alefc -6 link invokes (alef-ld,
# and the objfmt/isa objects it links) must NOT carry COVFLAGS: a
# coverage-instrumented alef-ld writes .gcda next to its original
# compile path on every real user link and prints
# "libgcov profiling error: ... checksum" noise. In-tree test
# binaries keep $(CFLAGS) with coverage; shipped tools use this.
TOOLCFLAGS := $(CSTD) $(WARN) $(CPPFLAGS) -O2 -g -fcommon -MMD -MP

# Flags for building an alefc-*generated* .c (samples/, or any future
# `alefc foo.l`), as opposed to this project's own hand-authored
# sources above: -pthread (libalef, libalef/rt/posix/alef/, is
# pthread-based) and, deliberately, no -pedantic - alef-cc/cemit.c's
# own header documents exactly two constructs it emits that -pedantic
# would flag as GNU extensions rather than portability bugs (statement
# expressions, used for the tuple operator and `proc`/`task` argument
# marshaling), so holding *generated* code to that bar would be
# flagging cemit.c's own documented design, not a real problem in the
# translated program.
#
# -O2: `become f(args)` must run in constant stack space (21_become,
# become_mutual: millions of calls in a chain). The emitted C marks
# such calls with musttail where the compiler has that attribute
# (cemit_finish()); elsewhere it is the optimizer that turns those
# tail calls into jumps, which a compiler does not do without
# optimization.
SAMPLECFLAGS := -std=c99 -O2 -Wall -Wextra -I$(RUNTIMEINCDIR) -pthread

# globl.h declares several arrays (not[], inverted[], treeop[], and
# more as further files are ported) as `Extern T x[];` - deliberately
# unsized, because the *real*, sized-and-initialized definition lives
# in whichever single .c file owns that array (misc.c for the two
# above). That only links if the two are allowed to merge as the
# classic C "tentative definition" / common-symbol pattern - which
# GCC stopped doing by default from GCC 10 on (-fno-common became the
# default). -fcommon restores it; without it, every file this pattern
# appears in - not just misc.c - fails to link with "multiple
# definition of ...".
CFLAGS   := $(CSTD) $(WARN) $(CPPFLAGS) $(COVFLAGS) -fcommon -MMD -MP

# alef-cc/main.c is deliberately excluded from $(ALEFLIB): it's the
# compiler driver, not library code - it defines main() itself (via
# libc.h's `#define main p9main`) plus diag()/warn()/fatal()/yyerror(),
# which every test_<name>.c is written to stub out itself so it can
# run in isolation (see the test-linking rule below). If main.o were
# a member of the shared archive, resolving any other member's
# undefined diag()/fatal()/... would pull main.o in too - colliding
# with each test's own main()/diag() ("multiple definition of
# p9main"/"multiple definition of diag") and, transitively (main.o
# needs kinit()/typeinit()/yyparse()), dragging in lex.o and an
# unlinked reference to yylval/yyparse (only defined in the generated,
# not-yet-built-for-tests y.tab.c). Real C practice: main.o belongs
# only in the final executable, never in a library other things link
# against. It's built here (same pattern rule as everything else under
# alef-cc/) and used solely by the $(BOOTSTRAP_ALEFC) target further down.
#
# alef-cc/frontend/ is the lexer, parser, declarations, symbols, trees and
# types; alef-cc/middle/ the IR and the AST -> IR lowering (MIDDLEOBJS);
# alef-cc/backend/ the Backend registry and one directory per
# architecture (ARCHOBJS); alef-cc/ itself the compiler driver (main.c),
# the emission dispatch (codegen_c.c) and the C99 emitter (cemit.c).
FRONTENDDIR := $(SRCDIR)/frontend
BACKENDDIR  := $(SRCDIR)/backend
SRCS       := $(filter-out $(SRCDIR)/main.c,$(wildcard $(SRCDIR)/*.c)) \
	$(wildcard $(FRONTENDDIR)/*.c) $(BACKENDDIR)/backend.c
OBJS       := $(addprefix $(BUILDDIR)/,$(notdir $(SRCS:.c=.o)))
ALEFLIB    := $(BUILDDIR)/libalefcc.a
MAINOBJ    := $(BUILDDIR)/main.o
TESTSRCS   := $(wildcard $(UNITDIR)/test_*.c)
TESTBINS   := $(patsubst $(UNITDIR)/test_%.c,$(BUILDDIR)/test_%,$(TESTSRCS))

# samples/*.l: one whole Alef program per language feature (see
# the corresponding component), compiled by the real alefc into C99 and linked
# against libalef - the end-to-end regression suite: unlike
# tests/unit/test_<name>.c (which exercise this project's *own* C source
# directly), these exercise the compiler by actually compiling and
# running Alef source, the only thing tests/ can't do until this
# project's frontend is complete enough for it to work.
SAMPLESDIR      := samples
SAMPLESBUILDDIR := $(BUILDDIR)/samples
SAMPLESRCS      := $(wildcard $(SAMPLESDIR)/*.l)
SAMPLECS        := $(patsubst $(SAMPLESDIR)/%.l,$(SAMPLESBUILDDIR)/%.c,$(SAMPLESRCS))
SAMPLEBINS      := $(patsubst $(SAMPLESDIR)/%.l,$(SAMPLESBUILDDIR)/%,$(SAMPLESRCS))

# tests/syntax/*.l: one small program per grammar production of the
# reference manual (section 8) that samples/ doesn't already exercise.
# Same pipeline and expected-output check as samples/ (test-syntax);
# test-native-samples runs them through alefc -6 too (syntax/ entries
# in tests/native-samples.list).
SYNTAXDIR      := $(TESTDIR)/syntax
SYNTAXBUILDDIR := $(BUILDDIR)/syntax
SYNTAXSRCS     := $(wildcard $(SYNTAXDIR)/*.l)
SYNTAXBINS     := $(patsubst $(SYNTAXDIR)/%.l,$(SYNTAXBUILDDIR)/%,$(SYNTAXSRCS))

# tests/stress/*.l: concurrency stress programs. test-stress runs them
# on the normal build; test-tsan links them against a runtime and
# libalefstd built with -fsanitize=thread (build/tsan/), where any data
# race ends the run with a report.
STRESSDIR      := $(TESTDIR)/stress
STRESSBUILDDIR := $(BUILDDIR)/stress
STRESSSRCS     := $(wildcard $(STRESSDIR)/*.l)
STRESSBINS     := $(patsubst $(STRESSDIR)/%.l,$(STRESSBUILDDIR)/%,$(STRESSSRCS))
TSANDIR        := $(BUILDDIR)/tsan
TSANFLAGS      := -fsanitize=thread -g -O1 -fno-omit-frame-pointer
TSANRTOBJS     := $(addprefix $(TSANDIR)/rt/,$(notdir $(RUNTIMESRCS:.c=.o)))
TSANRTLIB      := $(TSANDIR)/libalefrt.a
TSANSTDOBJS    := $(patsubst libalef/std/%.l,$(TSANDIR)/lib/%.o,$(wildcard libalef/std/*.l))
TSANSTDLIB     := $(TSANDIR)/libalefstd.a
TSANSTRESSBINS := $(patsubst $(STRESSDIR)/%.l,$(TSANDIR)/stress/%,$(STRESSSRCS))
TSAN_OPTIONS_TEST := halt_on_error=1 exitcode=66 second_deadlock_stack=1

# libalef/std/*.l: real Alef-language standard library source this port
# compiles through its own alefc into build/libalefstd.a (see
# the corresponding component). Same build shape as libalefrt.a
# (alefc -> .c -> cc -> .o -> ar).
LIBDIR      := libalef/std
LIBBUILDDIR := $(BUILDDIR)/lib
LIBSRCS     := $(wildcard $(LIBDIR)/*.l)
LIBCS       := $(patsubst $(LIBDIR)/%.l,$(LIBBUILDDIR)/%.c,$(LIBSRCS))
LIBOBJS     := $(patsubst $(LIBDIR)/%.l,$(LIBBUILDDIR)/%.o,$(LIBSRCS))
LIBSTD      := $(BUILDDIR)/libalefstd.a
# Native (obj6) archive of the same sources, linked by `alefc -6` when
# present next to libalefrt.so (alefc/main.c).
LIBSTD6     := $(BUILDDIR)/libalefstd6.a
# What `alefc` links a hosted native program against: every test that
# links one needs these built first (a clean `make -j test` otherwise
# races them).
# The -fsanitize=undefined runtime (__ubsan_handle_*), linked by alefc
# when a program asks for the checks.
UBSANLIB6   := $(BUILDDIR)/libalefubsan6.a
HOSTEDRT    := $(RUNTIMESOLIB) $(LIBSTD6) $(RUNTIMELIB6) $(UBSANLIB6)
LIBOBJS6    := $(patsubst $(LIBDIR)/%.l,$(LIBBUILDDIR)/%6.o,$(LIBSRCS))

# ALEF_TARGETS selects which product descriptors under products/*.mk to
# load. Descriptors are Makefile fragments (no host text tools). Default
# all keeps every arch — same link set as before selective packaging.
# `native` is reserved (hosted product for the build host) and is not
# implemented yet — refuse it so it never silently becomes the default.
ALEF_TARGETS ?= all
ALEF_PROFILE ?= host
ifeq ($(strip $(ALEF_TARGETS)),native)
$(error ALEF_TARGETS=native is reserved; pass an explicit product (e.g. amd64-linux) until native is implemented)
endif
comma := ,
ALEF_EMPTY :=
ALEF_SPACE := $(ALEF_EMPTY) $(ALEF_EMPTY)
ALEF_SELECT_TARGETS :=
ALEF_SELECT_ARCHES :=
ALEF_SELECT_ARCH_DEFS :=
ALEF_SELECT_TABS :=
ALEF_SELECT_FORMATS :=
ALEF_SELECT_FEATURES :=
ALEF_SELECT_RUNTIMES :=
ifeq ($(strip $(ALEF_TARGETS)),all)
include $(sort $(wildcard products/*.mk))
else
include $(foreach t,$(subst $(comma), ,$(ALEF_TARGETS)),products/$(t).mk)
endif
ALEF_RESOLVED_TARGETS := $(sort $(ALEF_SELECT_TARGETS))
ALEF_RESOLVED_ARCHES := $(sort $(ALEF_SELECT_ARCHES))
ALEF_RESOLVED_TABS := $(sort $(ALEF_SELECT_TABS))
ALEF_RESOLVED_FORMATS := $(sort $(ALEF_SELECT_FORMATS))
ALEF_RESOLVED_RUNTIMES := $(sort $(ALEF_SELECT_RUNTIMES))
ALEF_RESOLVED_CAPABILITIES :=
ifneq ($(filter obj6,$(ALEF_RESOLVED_FORMATS)),)
ALEF_RESOLVED_CAPABILITIES += OBJ6
endif
ifneq ($(filter elf64,$(ALEF_RESOLVED_FORMATS)),)
ALEF_RESOLVED_CAPABILITIES += ELF
endif
ifneq ($(filter rawbin com,$(ALEF_RESOLVED_FORMATS)),)
ALEF_RESOLVED_CAPABILITIES += RAWBIN
endif
ifneq ($(filter freestanding,$(ALEF_SELECT_FEATURES)),)
ALEF_RESOLVED_CAPABILITIES += FREESTANDING
endif
ifneq ($(filter cpm_rt,$(ALEF_SELECT_FEATURES)),)
ALEF_RESOLVED_CAPABILITIES += CPM_RT
endif
ifneq ($(filter posix_rt,$(ALEF_SELECT_FEATURES)),)
ALEF_RESOLVED_CAPABILITIES += POSIX_RT
endif
ifneq ($(filter dynlink,$(ALEF_SELECT_FEATURES)),)
ALEF_RESOLVED_CAPABILITIES += DYNLINK
endif
ifneq ($(filter dwarf,$(ALEF_SELECT_FEATURES)),)
ALEF_RESOLVED_CAPABILITIES += DWARF
endif
ALEF_RESOLVED_CAPABILITIES := $(sort $(ALEF_RESOLVED_CAPABILITIES))
ifeq ($(strip $(ALEF_RESOLVED_ARCHES)),)
$(error ALEF_TARGETS='$(ALEF_TARGETS)' selected no architectures — check products/*.mk)
endif
# -DALEF_ARCH_* come from products/*.mk (ALEF_SELECT_ARCH_DEFS), not a
# hard-coded arch list in this Makefile.
ALEF_ARCH_DEFS := $(sort $(ALEF_SELECT_ARCH_DEFS))
ALEF_FEATURE_DEFS :=
ifneq ($(filter ELF,$(ALEF_RESOLVED_CAPABILITIES)),)
ALEF_FEATURE_DEFS += -DALEF_FEATURE_ELF
endif
ifneq ($(filter DWARF,$(ALEF_RESOLVED_CAPABILITIES)),)
ALEF_FEATURE_DEFS += -DALEF_FEATURE_DWARF
endif
ifneq ($(filter RAWBIN,$(ALEF_RESOLVED_CAPABILITIES)),)
ALEF_FEATURE_DEFS += -DALEF_FEATURE_RAWBIN
endif
ifneq ($(filter DYNLINK,$(ALEF_RESOLVED_CAPABILITIES)),)
ALEF_FEATURE_DEFS += -DALEF_FEATURE_DYNLINK
endif
ifneq ($(filter FREESTANDING,$(ALEF_RESOLVED_CAPABILITIES)),)
ALEF_FEATURE_DEFS += -DALEF_FEATURE_FREESTANDING
endif
# CFLAGS/TOOLCFLAGS already expanded CPPFLAGS with := — append defs here.
CFLAGS += $(ALEF_ARCH_DEFS) $(ALEF_FEATURE_DEFS)
TOOLCFLAGS += $(ALEF_ARCH_DEFS) $(ALEF_FEATURE_DEFS)

# The sources that test these definitions (alef-cc/backend.c, the backend
# registry, and alef-ld) depend on this stamp, rewritten only when the
# selection changes: switching ALEF_TARGETS in one build directory rebuilds
# them instead of linking a registry built for other architectures.
CONFIGSTAMP := $(BUILDDIR)/config.stamp
CONFIGDEFS  := $(strip $(ALEF_ARCH_DEFS) $(ALEF_FEATURE_DEFS))

# alef-cc/backend/<arch>/: the native backends, real machine code with no
# gcc/clang/binutils in the path that turns a program into a binary.
# Same "auto-picked-up" idea as $(RUNTIMESRCS)/$(LIBSRCS) above, kept as
# its own small wildcard rather than folded into $(SRCS) because
# $(ALEFLIB) itself (backend.o, the registry) references every selected
# backend's descriptor - every target that links $(ALEFLIB) needs
# $(ARCHOBJS) too (see $(BOOTSTRAP_ALEFC) and the generic
# $(BUILDDIR)/test_% rule below). Defined here, ahead of every
# rule that references it in a prerequisite list, deliberately: GNU
# Make expands a rule's prerequisites when that rule is PARSED, not
# lazily at build time (unlike its recipe body) - a `:=` variable used
# in a prerequisite list before this point in the file would still
# read as empty right here, silently dropping amd64-asm6.o/amd64-emit.o from
# the dependency graph even though the recipe line further down still
# names them (confirmed the hard way: `make test` linked against
# .o files that were never actually built as a prerequisite of
# anything, failing with "cannot find build/amd64-asm6.o").
# Backends under alef-cc/backend/<arch>/ — selected purely by ALEF_RESOLVED_ARCHES
# (from products/*.mk). Object names: build/<arch>-<stem>.o
ARCHROOT   := $(BACKENDDIR)
ARCHOBJS :=
define ALEF_ADD_ARCH_OBJS
ARCHOBJS += $$(patsubst $$(ARCHROOT)/$(1)/%.c,$$(BUILDDIR)/$(1)-%.o,$$(wildcard $$(ARCHROOT)/$(1)/*.c))
endef
$(foreach a,$(ALEF_RESOLVED_ARCHES),$(eval $(call ALEF_ADD_ARCH_OBJS,$(a))))

# isa/isa_target.c provides target_load()/target_abi_reg() and is the only
# translation unit that includes the
# generated isa/build/architectures.h - native.c (ARCHOBJS) is its
# real consumer, but it isn't itself one of native.c's own *.c
# siblings (isa/ is architecture-neutral, same reasoning FMTOBJS
# already gives for objfmt/), so it gets its own small variable instead
# of joining ARCHOBJS's own wildcard - every place ARCHOBJS is linked
# needs this too (grep for both together).
TARGETOBJ  := $(BUILDDIR)/isa-target.o
TARGETINFOOBJ := $(BUILDDIR)/target-info.o
TARGETDESCOBJ := $(BUILDDIR)/target-desc.o
OBJS += $(TARGETINFOOBJ) $(TARGETDESCOBJ)
# Middle end (alef-cc/middle/): the Alef IR and AST -> IR lowering.
MIDDLEOBJS := $(patsubst alef-cc/middle/%.c,$(BUILDDIR)/middle-%.o,$(wildcard alef-cc/middle/*.c))
OBJS += $(MIDDLEOBJS)
# The assembler library (alef-as/{parse,encode,asmlib}.c) is linked into
# the compiler too: GNU inline asm is assembled by the same table-driven
# encoder alef-as uses for .s files.
ASMLIBOBJS := $(addprefix $(BUILDDIR)/alef-as-obj/,parse.o encode.o asmlib.o roles.o)

# objfmt/: obj6.c/elf64.c - genuinely architecture-neutral object/ELF-
# writing infrastructure (obj6write()/obj6read() and elf64write() know
# nothing about amd64 specifically; ARCHDIR's own native.c/asm6.c
# still do), shared by alefc's -6 backend, alef-ld, and alef-as alike
# and is therefore NOT
# part of $(ARCHDIR)'s own wildcard/pattern rule, on purpose.
FMTDIR     := objfmt
FMTOBJS    := $(BUILDDIR)/fmt-obj6.o
ifneq ($(filter ELF,$(ALEF_RESOLVED_CAPABILITIES)),)
FMTOBJS    += $(BUILDDIR)/fmt-elf64.o
FMTOBJS    += $(BUILDDIR)/fmt-elf32.o
endif
ifneq ($(filter DWARF,$(ALEF_RESOLVED_CAPABILITIES)),)
FMTOBJS    += $(BUILDDIR)/fmt-dwarf.o
endif

# Stage 1 (system cc): bootstrap driver/compiler. Not what `install`
# ships - only the seed that self-host uses to compile the real
# toolchain. Names carry `-bootstrap` so they never collide with the
# self-hosted `alefc`/`alef-cc` that stage 2 writes under the final names.
BOOTSTRAP_ALEFC  := $(BUILDDIR)/alefc-bootstrap
BOOTSTRAP_ALEFCC := $(BUILDDIR)/alef-cc-bootstrap

# Stage 2 (self-host): final names. `make`/`all` and `install` ship these.
ALEFC  := $(BUILDDIR)/alefc
ALEFCC := $(BUILDDIR)/alef-cc

# Bootstrap pair plus as/ld (as/ld stay cc-built; self-host does not
# rebuild them).
NATIVETOOLS := $(BOOTSTRAP_ALEFC) $(BOOTSTRAP_ALEFCC) $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld

# Where `install`/`uninstall` put the toolchain - standard GNU
# convention (DESTDIR for staged/packaged installs, PREFIX for the
# real final path). Default /usr/local; override as needed:
#   make install PREFIX=/opt/alef
#
# Sysroot layout under $(PREFIX)/lib/alef:
#   include/…                 # shared Alef/libc headers (install-alef-libc)
#   targets/<target>/lib/     # per-product runtimes (bare ≠ cpm)
#   machines/                 # boards (.board) and their memory maps (.mem)
#   common/                   # reserved shared bits
PREFIX  ?= /usr/local
ifeq ($(strip $(PREFIX)),)
override PREFIX := /usr/local
endif
Z80CPMLIB := $(BUILDDIR)/libcpm-z80.a
# The Z80 family: every processor is an architecture of its own
# (isa/tables/<cpu>.tab, products <cpu>-cpm/<cpu>-bare) sharing the z80
# code generator. Runtimes are built per processor with its own -march=
# (the 8080's BDOS glue is its own: runtime/cpm/8080, no IX).
Z80FAMILY := 8080 z80 z180 ez80 r800 z280
Z80FAMILY_LIBCPUS := $(Z80FAMILY)
BINDIR  := $(DESTDIR)$(PREFIX)/bin
MAN1DIR := $(DESTDIR)$(PREFIX)/share/man/man1
DOCDIR  := $(DESTDIR)$(PREFIX)/share/doc/alef
ALEFROOT := $(PREFIX)/lib/alef
ALEFINCLUDEDIR := $(ALEFROOT)/include/alef
ALEFLIBCINCDIR := $(ALEFROOT)/include
ALEFLIBCLIBDIR := $(ALEFROOT)/lib
INSTALLALEFINCLUDEDIR := $(DESTDIR)$(ALEFINCLUDEDIR)
INSTALLALEFLIBCINCDIR := $(DESTDIR)$(ALEFLIBCINCDIR)
INSTALLALEFLIBCLIBDIR := $(DESTDIR)$(ALEFLIBCLIBDIR)
INSTALLTARGETSDIR := $(DESTDIR)$(ALEFROOT)/targets
INSTALLMACHINESDIR := $(DESTDIR)$(ALEFROOT)/machines
INSTALLCOMMONDIR := $(DESTDIR)$(ALEFROOT)/common
LIBCARCH ?= x86_64
# Default hosted install: C99 + POSIX (libposix.a, crt1.o, unistd.h, …).
# Override with LIBCPLATFORM=bare for a C99-only sysroot.
LIBCPLATFORM ?= unix

.PHONY: $(addprefix test-cpu-,$(Z80FAMILY))
.PHONY: FORCE all test measure-code-size measure-speed test-selfhost test-architecture test-ir test-driver test-stdlib test-libc-c test-libposix test-libc-asm test-bare test-cpus test-bare-z80 test-bare-amd64 test-bare-riscv64 test-z80-cpm test-amd64-linux test-riscv64-linux test-target-print test-sysroot test-install-filter test-target-matrix test-size-gates test-samples test-syntax test-stress test-tsan test-units test-fuzz fuzz soak test-native-samples test-pipeline-parity measure-process-overhead test-runtime-sanitize valgrind-runtime test-native test-switch-lowering test-z80-native test-riscv64-native test-native-diag test-object test-link test-data-model test-alef-libc test-c99 test-libm valgrind coverage clean selfhost install install-alef-libc build-alef-libc install-optional-runtimes install-target-sysroots install-toolchain-conf uninstall check-six-coverage compare-codegen print-targets print-archobjs

# Default `make`/`all`: self-hosted toolchain for every product in
# ALEF_TARGETS (default `all`), plus the host dynlib / cross libc when
# those products need them. `install` ships the same set.
all: $(ALEFC)

print-targets:
	@echo ALEF_TARGETS=$(ALEF_TARGETS)
	@echo ALEF_PROFILE=$(ALEF_PROFILE)
	@echo ALEF_RESOLVED_TARGETS=$(ALEF_RESOLVED_TARGETS)
	@echo ALEF_RESOLVED_ARCHES=$(ALEF_RESOLVED_ARCHES)
	@echo ALEF_RESOLVED_TABS=$(ALEF_RESOLVED_TABS)
	@echo ALEF_RESOLVED_FORMATS=$(ALEF_RESOLVED_FORMATS)
	@echo ALEF_RESOLVED_CAPABILITIES=$(ALEF_RESOLVED_CAPABILITIES)
	@echo ALEF_RESOLVED_RUNTIMES=$(ALEF_RESOLVED_RUNTIMES)
	@echo INSTALL_HOST_DYNLIB=$(INSTALL_HOST_DYNLIB)
	@echo INSTALL_CROSS_LIBC=$(INSTALL_CROSS_LIBC)

print-archobjs:
	@echo $(ARCHOBJS)

selfhost: $(ALEFC)

# install/uninstall copy the SELF-HOSTED toolchain out of build/ into
# PREFIX (default /usr/local). Packaging only; day-to-day use is
# `build/alefc` in this tree. Override with PREFIX=/opt/alef etc.
#
# Per-target runtimes under lib/alef/targets/<target>/lib/.
# Host libalefrt.so and alef/libc only when the selected products need them.
INSTALL_TARGET_DEPS :=
# The Z80 family: platform support, soft arithmetic and the Alef runtime
# for each selected processor/product.
INSTALL_TARGET_DEPS += $(foreach c,$(Z80FAMILY_LIBCPUS),\
	$(if $(filter $(c)-bare,$(ALEF_RESOLVED_TARGETS)),$(BUILDDIR)/rtsoft-$(c).a $(BUILDDIR)/libalef-$(c)-bare.a $(BUILDDIR)/libc-$(c)-bare.a $(BUILDDIR)/targets/$(c)-bare/include/stdio.h) \
	$(if $(filter $(c)-cpm,$(ALEF_RESOLVED_TARGETS)),$(BUILDDIR)/rtsoft-$(c).a $(BUILDDIR)/libcpm-$(c).a $(BUILDDIR)/libalef-$(c).a $(BUILDDIR)/libc-$(c).a $(BUILDDIR)/targets/$(c)-cpm/include/stdio.h))
# RISC-V: the portable Alef runtime, Linux and bare.
INSTALL_TARGET_DEPS += $(if $(filter riscv64-linux,$(ALEF_RESOLVED_TARGETS)),$(BUILDDIR)/libalef-riscv64.a) \
	$(if $(filter riscv64-bare,$(ALEF_RESOLVED_TARGETS)),$(BUILDDIR)/libalef-riscv64-bare.a)

# Host dynamic runtime (Plan9-port libalefrt) — only for hosted linux products.
INSTALL_HOST_DYNLIB :=
ifneq ($(filter DYNLINK POSIX_RT,$(ALEF_RESOLVED_CAPABILITIES)),)
INSTALL_HOST_DYNLIB := 1
endif

# Cross alef/libc sysroot — when a *-linux product is selected (default
# ALEF_TARGETS=all includes them). Built/installed as PLATFORM=unix so
# the shared include/ + lib/{libc,libposix,crt1} are usable by hosted
# programs (vix, …), not only freestanding C99.
INSTALL_CROSS_LIBC :=
ifneq ($(filter amd64-linux x86_64-linux riscv64-linux,$(ALEF_RESOLVED_TARGETS)),)
INSTALL_CROSS_LIBC := 1
endif

# Finish wiring `all` once install filters are known.
all: $(INSTALL_TARGET_DEPS)
ifneq ($(INSTALL_HOST_DYNLIB),)
all: $(RUNTIMESOLIB)
endif
ifneq ($(INSTALL_CROSS_LIBC),)
all: build-alef-libc
endif

# Board/layout files tied to resolved products (no other-target leftovers).
INSTALL_MACHINE_FILES :=
# The z80-* boards and layouts describe machines any Z80-family
# processor can sit in.
ifneq ($(filter $(addsuffix -bare,$(Z80FAMILY)),$(ALEF_RESOLVED_TARGETS)),)
INSTALL_MACHINE_FILES += machines/z80-romram.board machines/z80-flat.board \
	machines/z80-romram.mem machines/z80-romload.mem machines/z80-flat.mem
endif
ifneq ($(filter $(addsuffix -cpm,$(Z80FAMILY)),$(ALEF_RESOLVED_TARGETS)),)
INSTALL_MACHINE_FILES += machines/z80-cpm.board machines/z80-cpm.mem
endif

# toolchain.conf: what this install actually ships (driver does not guess).
ALEF_MANIFEST_TARGETS := $(subst $(ALEF_SPACE),$(comma),$(strip $(ALEF_RESOLVED_TARGETS)))
ALEF_MANIFEST_ARCHES := $(subst $(ALEF_SPACE),$(comma),$(strip $(ALEF_RESOLVED_ARCHES)))
ALEF_MANIFEST_FEATURES := $(subst $(ALEF_SPACE),$(comma),$(strip $(sort $(ALEF_RESOLVED_FORMATS) $(ALEF_SELECT_FEATURES))))

install-toolchain-conf:
	install -d $(DESTDIR)$(ALEFROOT)
	@printf 'profile=%s\n' '$(ALEF_PROFILE)' > $(DESTDIR)$(ALEFROOT)/toolchain.conf
	@printf 'targets=%s\n' '$(ALEF_MANIFEST_TARGETS)' >> $(DESTDIR)$(ALEFROOT)/toolchain.conf
	@printf 'architectures=%s\n' '$(ALEF_MANIFEST_ARCHES)' >> $(DESTDIR)$(ALEFROOT)/toolchain.conf
	@printf 'features=%s\n' '$(ALEF_MANIFEST_FEATURES)' >> $(DESTDIR)$(ALEFROOT)/toolchain.conf

# Stage target sysroots + the matching machines (boards and memory maps). No selfhost required.
install-target-sysroots: $(INSTALL_TARGET_DEPS) install-toolchain-conf
	install -d $(INSTALLCOMMONDIR)
ifneq ($(strip $(INSTALL_MACHINE_FILES)),)
	install -d $(INSTALLMACHINESDIR)
	install -m644 $(INSTALL_MACHINE_FILES) $(INSTALLMACHINESDIR)/
endif
	$(foreach c,$(Z80FAMILY_LIBCPUS),\
		$(if $(filter $(c)-bare,$(ALEF_RESOLVED_TARGETS)),\
			install -d $(INSTALLTARGETSDIR)/$(c)-bare/lib && \
			install -m644 $(BUILDDIR)/rtsoft-$(c).a $(BUILDDIR)/libalef-$(c)-bare.a $(BUILDDIR)/libc-$(c)-bare.a $(INSTALLTARGETSDIR)/$(c)-bare/lib/ && \
			rm -rf $(INSTALLTARGETSDIR)/$(c)-bare/include && cp -R $(BUILDDIR)/targets/$(c)-bare/include $(INSTALLTARGETSDIR)/$(c)-bare/include &&) \
		$(if $(filter $(c)-cpm,$(ALEF_RESOLVED_TARGETS)),\
			install -d $(INSTALLTARGETSDIR)/$(c)-cpm/lib && \
			install -m644 $(BUILDDIR)/libcpm-$(c).a $(BUILDDIR)/rtsoft-$(c).a $(BUILDDIR)/libalef-$(c).a $(BUILDDIR)/libc-$(c).a $(INSTALLTARGETSDIR)/$(c)-cpm/lib/ && \
			rm -rf $(INSTALLTARGETSDIR)/$(c)-cpm/include && cp -R $(BUILDDIR)/targets/$(c)-cpm/include $(INSTALLTARGETSDIR)/$(c)-cpm/include &&)) true
	$(if $(filter riscv64-linux,$(ALEF_RESOLVED_TARGETS)),\
		install -d $(INSTALLTARGETSDIR)/riscv64-linux/lib && \
		install -m644 $(BUILDDIR)/libalef-riscv64.a $(INSTALLTARGETSDIR)/riscv64-linux/lib/)
	$(if $(filter riscv64-bare,$(ALEF_RESOLVED_TARGETS)),\
		install -d $(INSTALLTARGETSDIR)/riscv64-bare/lib && \
		install -m644 $(BUILDDIR)/libalef-riscv64-bare.a $(INSTALLTARGETSDIR)/riscv64-bare/lib/)

install: selfhost install-target-sysroots
ifneq ($(INSTALL_HOST_DYNLIB),)
install: $(RUNTIMESOLIB)
endif
	install -d $(BINDIR)
	install -d $(INSTALLALEFINCLUDEDIR)
	install -m755 $(ALEFC) $(BINDIR)/alefc
	install -m755 $(ALEFCC) $(BINDIR)/alef-cc
	install -m755 $(BUILDDIR)/alef-as $(BINDIR)/alef-as
	install -m755 $(BUILDDIR)/alef-ld $(BINDIR)/alef-ld
	install -m644 $(INCDIR)/alef/*.h $(INSTALLALEFINCLUDEDIR)/
	install -d $(INSTALLALEFINCLUDEDIR)/../hostshim/sys
	install -m644 $(INCDIR)/hostshim/sys/cdefs.h $(INSTALLALEFINCLUDEDIR)/../hostshim/sys/
	install -m644 $(INCDIR)/alefc-predef.h $(INSTALLALEFINCLUDEDIR)/../
	install -d $(MAN1DIR) $(DOCDIR)
	install -m644 man/1/alefc $(MAN1DIR)/alefc.1
	install -m644 LICENSE $(DOCDIR)/
	@$(MAKE) --no-print-directory install-optional-runtimes

# Host libalefrt.so and/or alef/libc — only when ALEF_TARGETS needs them.
install-optional-runtimes: $(if $(INSTALL_HOST_DYNLIB),$(LIBSTD6) $(RUNTIMELIB6) $(UBSANLIB6))
ifneq ($(INSTALL_HOST_DYNLIB),)
	install -d $(BINDIR)
	install -m755 $(RUNTIMESOLIB) $(BINDIR)/libalefrt.so
	@# alefc links the Alef standard library from next to itself
	@# (alefc/main.c toolpath "libalefstd6.a"): <alef.h>'s Arg,
	@# fatal, strtoi, RWlock/Ref, <regexp.h>, ... and libalefrt6.a for -static.
	install -m644 $(LIBSTD6) $(BINDIR)/libalefstd6.a
	install -m644 $(RUNTIMELIB6) $(BINDIR)/libalefrt6.a
	install -m644 $(UBSANLIB6) $(BINDIR)/libalefubsan6.a
endif
ifneq ($(INSTALL_CROSS_LIBC),)
	$(MAKE) install-alef-libc
endif

# Stage or install the alef/libc cross libc + Alef language headers
# into $(PREFIX)/lib/alef/. Safe with DESTDIR= for packaging / tests
# (does not require selfhost - uses the bootstrap driver).
# Default PLATFORM=unix (LIBCPLATFORM): libc.a + libposix.a + crt1.o +
# POSIX headers. Use LIBCPLATFORM=bare for C99-only.
# The libc tree builds under this BUILDDIR, with this BUILDDIR's
# assembler (its own defaults name ../build).
LIBCMAKEVARS = ARCH=$(LIBCARCH) PLATFORM=$(LIBCPLATFORM) \
	ALEFC=$(abspath $(BOOTSTRAP_ALEFC)) ALEFAS=$(abspath $(BUILDDIR)/alef-as) \
	BUILD_DIR=$(abspath $(BUILDDIR))/libc/$(LIBCARCH)-$(LIBCPLATFORM)

build-alef-libc: $(BOOTSTRAP_ALEFC) $(BUILDDIR)/alef-as
	$(MAKE) -C libc $(LIBCMAKEVARS)

install-alef-libc: build-alef-libc
	$(MAKE) -C libc $(LIBCMAKEVARS) PREFIX=$(PREFIX) DESTDIR=$(DESTDIR) install
	install -d $(INSTALLALEFINCLUDEDIR)
	install -m644 $(INCDIR)/alef/*.h $(INSTALLALEFINCLUDEDIR)/
	install -m644 $(INCDIR)/alefc-predef.h $(INSTALLALEFINCLUDEDIR)/../

uninstall:
	rm -f $(BINDIR)/alefc $(BINDIR)/alef-cc $(BINDIR)/alef-as $(BINDIR)/alef-ld $(BINDIR)/libalefrt.so $(BINDIR)/libalefstd6.a $(BINDIR)/libalefrt6.a $(BINDIR)/libalefubsan6.a
	-$(MAKE) -C libc ARCH=$(LIBCARCH) PLATFORM=$(LIBCPLATFORM) PREFIX=$(PREFIX) DESTDIR=$(DESTDIR) uninstall
	rm -rf $(DESTDIR)$(ALEFROOT)
	rm -f $(MAN1DIR)/alefc.1
	rm -rf $(DOCDIR)

$(BUILDDIR) $(RUNTIMEBUILDDIR) $(RUNTIMEPICBUILDDIR) $(RUNTIME6BUILDDIR):
	mkdir -p $@

# parl.y (the grammar) generates y.tab.c/y.tab.h - build artifacts,
# not committed source, and NOT part of $(SRCS)/$(OBJS)/$(ALEFLIB):
# y.tab.c's parser actions call into essentially the whole compiler
# (type.c, decl.c, func.c, pack.c, ...), so pulling it into every test
# binary would mean stubbing dozens of functions per test just to
# link. It's built as its own object (see the y.tab.o/alefc rules
# below) and linked only into the real alefc executable, which needs
# and provides all of it. Test binaries keep using just y.tab.h's
# token/type declarations, needed by lex.c and tree.c.
$(BUILDDIR)/y.tab.c $(BUILDDIR)/y.tab.h &: $(FRONTENDDIR)/parl.y | $(BUILDDIR)
	$(YACC) -d $< -o $(BUILDDIR)/y.tab.c

$(BUILDDIR)/%.o: $(SRCDIR)/%.c $(BUILDDIR)/y.tab.h | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILDDIR)/%.o: $(FRONTENDDIR)/%.c $(BUILDDIR)/y.tab.h | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILDDIR)/backend.o: $(BACKENDDIR)/backend.c $(BACKENDDIR)/backend.h | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Runtime sources live under common/{fmt,utf,bio}/, posix/, and
# posix/alef/ but all land as flat .o files in $(RUNTIMEBUILDDIR);
# vpath tells make where to find each %.c stem.
vpath %.c $(RUNTIMEPOSIX) $(RUNTIMECOMMON)/fmt $(RUNTIMECOMMON)/utf $(RUNTIMECOMMON)/bio $(RUNTIMEPOSIX)/alef

$(RUNTIMEBUILDDIR)/%.o: %.c | $(RUNTIMEBUILDDIR)
	$(CC) $(RUNTIMECFLAGS) -c $< -o $@

$(RUNTIMELIB): $(RUNTIMEOBJS) | $(BUILDDIR)
	ar rcs $@ $(RUNTIMEOBJS)

$(RUNTIMEPICBUILDDIR)/%.o: %.c $(BOOTSTRAP_ALEFC) | $(RUNTIMEPICBUILDDIR)
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) $(RUNTIMEPICFLAGS) -c -o $@ $<

$(RUNTIMEPICBUILDDIR)/alef_atomic.o: libc/src/thread/alef_atomic.c $(BOOTSTRAP_ALEFC) | $(RUNTIMEPICBUILDDIR)
	$(BOOTSTRAP_ALEFC) -fPIC -Ilibc/src/internal -Ilibc/arch/$(or $(LIBCARCH),x86_64) \
		-Ilibc/arch/generic -c -o $@ $<

# -soname: the string embedded as this .so's own DT_SONAME - harmless
# here (alef-ld's own dynamic-import machinery never reads it back;
# `-extralib`'s own note in link.c explains why the DT_NEEDED string it
# emits is just this file's own basename instead), but it keeps this
# inspectable with ordinary system tools (ldd, readelf). A shared
# object depends only on what its link line names, besides libc: libm
# is named here (the host compiler knows where it lives).
$(RUNTIMESOLIB): $(RUNTIMEPICOBJS) $(BUILDDIR)/alef-ld | $(BUILDDIR)
	$(BUILDDIR)/alef-ld -shared -soname libalefrt.so \
		-extralib $$($(CC) -print-file-name=libm.so.6) -o $@ $(RUNTIMEPICOBJS)

# H1: same runtime sources via alefc -6 against alef/libc → libalefrt6.a.
# Objects wait on the unix sysroot once (order-only), not per-file remakes.
$(LIBCUNIXDIR)/libc.a: $(BOOTSTRAP_ALEFC)
	@$(MAKE) --no-print-directory build-alef-libc LIBCPLATFORM=unix

$(RUNTIME6BUILDDIR)/%.o: %.c $(BOOTSTRAP_ALEFC) | $(RUNTIME6BUILDDIR) $(LIBCUNIXDIR)/libc.a
	ALEF_NOSTDINC=1 ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -fPIE -c -std=gnu11 \
		$(RUNTIME6FLAGS) -o $@ $<

$(RUNTIMELIB6): $(RUNTIME6OBJS) | $(BUILDDIR)
	ar rcs $@ $(RUNTIME6OBJS)

$(RUNTIME6BUILDDIR)/ubsan.o: $(RUNTIMECOMMON)/ubsan/ubsan.c $(BOOTSTRAP_ALEFC) | $(RUNTIME6BUILDDIR) $(LIBCUNIXDIR)/libc.a
	ALEF_NOSTDINC=1 ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -fPIE -c -std=gnu11 \
		$(RUNTIME6FLAGS) -o $@ $<

$(UBSANLIB6): $(RUNTIME6BUILDDIR)/ubsan.o | $(BUILDDIR)
	ar rcs $@ $<

# As an archive, not linked directly: as ported files start calling
# into each other (tree.c calling misc.c's an()/dupn(), and only
# growing from here), every test binary needs the whole compiler-so-
# far available - but archive members are only pulled in to resolve a
# symbol actually referenced, so test_mpatof (which needs nothing from
# misc.c/tree.c) still doesn't have to satisfy misc.o's/tree.o's own
# undefined references (diag(), fatal(), ...) just because those
# object files exist. Directly listing $(OBJS) on the link line
# instead would force every one of them fully in, whether the test
# needs it or not.
$(CONFIGSTAMP): FORCE | $(BUILDDIR)
	@printf '%s\n' '$(CONFIGDEFS)' | cmp -s - $@ || printf '%s\n' '$(CONFIGDEFS)' > $@

$(BUILDDIR)/backend.o: $(CONFIGSTAMP)

$(ALEFLIB): $(OBJS) | $(BUILDDIR)
	$(RM) $@
	ar rcs $@ $(OBJS)

# test_<name>.c is named after the alef-cc/<name>.c it primarily exercises.
# Symbols a test still needs that nothing ported yet provides (diag(),
# warn(), ...) are stubbed in the test .c file itself; since each test
# is its own binary, two test files stubbing the same not-yet-real
# symbol never collide.
$(BUILDDIR)/test_%: $(UNITDIR)/test_%.c $(ALEFLIB) $(RUNTIMELIB) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_$*.c $(ALEFLIB) $(LDLIBS) -o $@

$(TARGETINFOOBJ): target/target_info.c target/target_info.h | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) -Itarget -c $< -o $@

$(BUILDDIR)/test_target_info: $(UNITDIR)/test_target_info.c $(TARGETINFOOBJ) | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) $(UNITDIR)/test_target_info.c $(TARGETINFOOBJ) -o $@

$(BUILDDIR)/middle-%.o: alef-cc/middle/%.c $(wildcard alef-cc/middle/*.h) $(BUILDDIR)/y.tab.h | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGETDESCOBJ): target/target.c target/target.h target/target_info.h | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) -Itarget -c $< -o $@

# Alef IR (alef-cc/middle/): plain C99 with no frontend or backend
# dependency; its unit test links nothing else.
MIDDLESRCS := alef-cc/middle/ir.c alef-cc/middle/inline.c alef-cc/middle/opt.c alef-cc/middle/verify.c

$(BUILDDIR)/test_ir: $(UNITDIR)/test_ir.c $(MIDDLESRCS) alef-cc/middle/ir.h | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) $(UNITDIR)/test_ir.c $(MIDDLESRCS) -o $@

$(BUILDDIR)/test_target: $(UNITDIR)/test_target.c $(TARGETDESCOBJ) $(TARGETINFOOBJ) | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) $(UNITDIR)/test_target.c $(TARGETDESCOBJ) $(TARGETINFOOBJ) -o $@

# test_misc and test_tree are the existing tests whose own symbol
# references happen to pull codegen_c.o in from $(ALEFLIB) (they
# already needed cemit.c's own cemit_*() resolved the same way, from
# the same archive member, before alef-cc/backend/amd64/ existed) - now that
# codegen_c.c's fungen()/gendata()/objfile() also unconditionally
# reference six_func()/six_global()/six_finish() (see codegen_c.c's
# own note), these two need $(ARCHOBJS) AND $(FMTOBJS) linked in too. Deliberately NOT
# added to the generic rule above: test_mpatof doesn't pull in
# codegen_c.o at all and doesn't stub fatal() itself (never needed to)
# - linking $(ARCHOBJS)/$(FMTOBJS) into it unconditionally would add an unresolved
# `fatal` reference (native.c calls it) it has no reason to carry. An
# exact target match overrides the generic pattern rule for these two
# names, same idea as test_switch_amd64 above.
$(BUILDDIR)/test_misc: $(UNITDIR)/test_misc.c $(ALEFLIB) $(RUNTIMELIB) $(ARCHOBJS) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_misc.c $(ARCHOBJS) $(ALEFLIB) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) $(LDLIBS) -o $@

$(BUILDDIR)/test_tree: $(UNITDIR)/test_tree.c $(ALEFLIB) $(RUNTIMELIB) $(ARCHOBJS) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_tree.c $(ARCHOBJS) $(ALEFLIB) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) $(LDLIBS) -o $@

# Front-end tests (tests/unit/fe_harness.h): they run the parser, so they
# link y.tab.o and, like test_tree, the objects codegen_c.o pulls in.
FETESTS := lex parl decl type type2 type3 init func pack
$(addprefix $(BUILDDIR)/test_,$(FETESTS)): $(BUILDDIR)/test_%: $(UNITDIR)/test_%.c $(UNITDIR)/fe_harness.h $(BUILDDIR)/y.tab.o $(ALEFLIB) $(RUNTIMELIB) $(ARCHOBJS) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_$*.c $(BUILDDIR)/y.tab.o $(ARCHOBJS) $(ALEFLIB) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) $(LDLIBS) -o $@

# test_switch_amd64 is not a alef-cc/*.c test like the pattern rule above
# assumes: it exercises libalef/rt/posix/amd64/switch_amd64.S in
# complete isolation as a verified low-level context-switch building
# block, so it needs neither $(ALEFLIB) nor $(RUNTIMELIB). An exact
# target match here overrides the generic pattern rule for this one name.
$(BUILDDIR)/switch_amd64.o: $(RUNTIMEPOSIX)/amd64/switch_amd64.S | $(BUILDDIR)
	$(CC) -c $< -o $@

$(BUILDDIR)/test_switch_amd64: $(UNITDIR)/test_switch_amd64.c $(BUILDDIR)/switch_amd64.o | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) $(UNITDIR)/test_switch_amd64.c $(BUILDDIR)/switch_amd64.o -o $@

$(BUILDDIR)/test_task_runtime: $(UNITDIR)/test_task_runtime.c $(RUNTIMELIB) | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) -I$(RUNTIMEINCDIR) $(UNITDIR)/test_task_runtime.c $(RUNTIMELIB) -pthread -lm -o $@

test-runtime-sanitize: $(UNITDIR)/test_task_runtime.c $(RUNTIMELIB) | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) -I$(RUNTIMEINCDIR) -fsanitize=address -fno-omit-frame-pointer $(UNITDIR)/test_task_runtime.c $(RUNTIMELIB) -pthread -lm -o $(BUILDDIR)/test_task_runtime-asan
	ALEF_TEST_SKIP_OVERFLOW=1 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 $(BUILDDIR)/test_task_runtime-asan

valgrind-runtime: $(BUILDDIR)/test_task_runtime
	ALEF_TEST_SKIP_OVERFLOW=1 valgrind --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite --error-exitcode=99 $(BUILDDIR)/test_task_runtime

# A backend sees the IR and the compilation context, never the frontend
# (make test-architecture), so it needs no generated parser header.
# One pattern rule per selected arch: build/<arch>-foo.o ← backend/<arch>/foo.c
define ALEF_ARCH_OBJ_RULE
$$(BUILDDIR)/$(1)-%.o: $$(ARCHROOT)/$(1)/%.c | $$(BUILDDIR)
	$$(CC) $$(CFLAGS) -c $$< -o $$@
endef
$(foreach a,$(ALEF_RESOLVED_ARCHES),$(eval $(call ALEF_ARCH_OBJ_RULE,$(a))))

# objfmt/*.c: plain standalone C (no front-end/ARCHDIR include needs at
# all - obj6.h/elf64.h only ever include reloc.h, a sibling file) -
# $(CFLAGS) still used, not just $(CSTD) $(WARN), so these stay built
# with --coverage like everything else (the link steps below need the
# same flag or the gcov runtime symbols they reference go unresolved).
$(BUILDDIR)/fmt-%.o: $(FMTDIR)/%.c | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILDDIR)/test_elf64: $(UNITDIR)/test_elf64.c $(BUILDDIR)/fmt-elf64.o | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_elf64.c $(BUILDDIR)/fmt-elf64.o -o $@

# includes listing.c, for its static pinst()
$(BUILDDIR)/test_encoders: $(UNITDIR)/test_encoders.c alef-cc/backend/amd64/listing.c alef-cc/backend/amd64/six.h $(BUILDDIR)/y.tab.o $(ALEFLIB) $(RUNTIMELIB) $(ARCHOBJS) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_encoders.c $(BUILDDIR)/y.tab.o $(ARCHOBJS) $(ALEFLIB) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) $(LDLIBS) -o $@

$(BUILDDIR)/test_peep: $(UNITDIR)/test_peep.c $(BUILDDIR)/amd64-peep.o $(BUILDDIR)/amd64-asm6.o | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_peep.c $(BUILDDIR)/amd64-peep.o $(BUILDDIR)/amd64-asm6.o -o $@

$(BUILDDIR)/test_six: $(UNITDIR)/test_six.c $(BUILDDIR)/fmt-elf64.o $(BUILDDIR)/amd64-asm6.o | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_six.c $(BUILDDIR)/fmt-elf64.o $(BUILDDIR)/amd64-asm6.o -o $@

$(BUILDDIR)/test_obj6: $(UNITDIR)/test_obj6.c $(BUILDDIR)/fmt-obj6.o | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_obj6.c $(BUILDDIR)/fmt-obj6.o -o $@

$(BUILDDIR)/test_pcrel: $(UNITDIR)/test_pcrel.c $(BUILDDIR)/fmt-obj6.o $(BUILDDIR)/alef-ld $(BOOTSTRAP_ALEFC) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_pcrel.c $(BUILDDIR)/fmt-obj6.o -o $@

$(BUILDDIR)/test_shared: $(UNITDIR)/test_shared.c $(BUILDDIR)/alef-ld $(BOOTSTRAP_ALEFC) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(UNITDIR)/test_shared.c -ldl -o $@

# The generated parser (y.tab.c, see the grouped rule above) plus
# main.o (excluded from $(ALEFLIB) - see the note by $(SRCS)) plus the
# rest of the ported compiler is the actual alefc executable.
$(BUILDDIR)/y.tab.o: $(BUILDDIR)/y.tab.c | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

# codegen_c.c (in $(ALEFLIB)) calls six_func()/six_global()/six_finish()
# unconditionally (guarded at runtime by nativebackend, not at link
# time - see its own note) so alefc itself needs $(ARCHOBJS) (native.c/
# asm6.c) AND $(FMTOBJS) (obj6.c/elf64.c, native.c's own only two real
# dependencies outside $(ARCHDIR) - see objfmt/'s own note above) linked
# in even though most builds never set -6.

# $(ARCHOBJS) first: the archive must still be read for what only a backend
# calls (ir_optimize()).
$(BOOTSTRAP_ALEFCC): $(MAINOBJ) $(BUILDDIR)/y.tab.o $(ALEFLIB) $(RUNTIMELIB) $(ARCHOBJS) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) | $(BUILDDIR)
	$(CC) $(CFLAGS) $(MAINOBJ) $(BUILDDIR)/y.tab.o $(ARCHOBJS) $(ALEFLIB) $(TARGETOBJ) $(FMTOBJS) $(ASMLIBOBJS) $(LDLIBS) -o $@

DRIVER_TARGET_SRCS := target/target.c target/target_info.c
$(BOOTSTRAP_ALEFC): alefc/main.c $(DRIVER_TARGET_SRCS) target/target.h target/target_info.h $(BUILDDIR)/isa/cpus.h $(BOOTSTRAP_ALEFCC) $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld | $(BUILDDIR)
	$(CC) -std=c99 -pedantic -Wall -Wextra -Iisa -I$(BUILDDIR)/isa -DALEF_INCLUDEDIR='"$(abspath $(INCDIR)/alef)"' -o $@ alefc/main.c $(DRIVER_TARGET_SRCS)

# alef-ld is the real linker: it reads N alefc -6 -o *.o object files (or ar(1)
# archives of them, e.g. lua/liblua.a) and writing one real ELF64
# executable via elf64write() - the exact same writer a single-file
# `-6` standalone build already uses. Deliberately standalone C, same
# as objfmt/elf64.c/objfmt/obj6.c (its own only two real dependencies, both
# reached via a plain relative #include, no -I flag needed at all) -
# no front-end (parl.h/globl.h), no $(ARCHDIR) either, needed at all,
# so it lives in its own separate top-level directory (alef-ld/, a
# sibling of $(ARCHDIR)/$(FMTDIR)/alef-as/, not nested under either).
# Built with $(TOOLCFLAGS) and dedicated non-coverage fmt objects: this
# binary is what every `alefc -6` link (and `make install`) runs, so
# coverage instrumentation here would spam libgcov on every real build.
LINK6DIR := alef-ld
TOOLFMTOBJS := $(BUILDDIR)/tool-fmt-obj6.o
ifneq ($(filter ELF,$(ALEF_RESOLVED_CAPABILITIES)),)
TOOLFMTOBJS += $(BUILDDIR)/tool-fmt-elf64.o
TOOLFMTOBJS += $(BUILDDIR)/tool-fmt-elf32.o
endif
ifneq ($(filter DWARF,$(ALEF_RESOLVED_CAPABILITIES)),)
TOOLFMTOBJS += $(BUILDDIR)/tool-fmt-dwarf.o
endif

$(BUILDDIR)/tool-fmt-%.o: $(FMTDIR)/%.c | $(BUILDDIR)
	$(CC) $(TOOLCFLAGS) -c $< -o $@

$(BUILDDIR)/alef-ld: $(LINK6DIR)/link.c $(LINK6DIR)/elfobj.h $(LINK6DIR)/memscript.c $(LINK6DIR)/memscript.h $(TOOLFMTOBJS) $(TARGETOBJ) $(CONFIGSTAMP) | $(BUILDDIR)
	$(CC) $(TOOLCFLAGS) $(LINK6DIR)/link.c $(LINK6DIR)/memscript.c $(TOOLFMTOBJS) $(TARGETOBJ) -o $@


# See the corresponding component: real .l programs compiled with -6 (the
# native amd64 backend, see the plan's implementation/the native backend), checked by
# exit code rather than stdout. Depends on $(BOOTSTRAP_ALEFC) directly
# (not $(ARCHOBJS) - alefc already links them) since it invokes alefc
# as a subprocess, unlike every other test here.
test-native: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_native_tests
	@$(TOOLSBUILD)/run_native_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG)

test-switch-lowering: $(BOOTSTRAP_ALEFCC) $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_switch_lowering_test
	@$(TOOLSBUILD)/run_switch_lowering_test $(BOOTSTRAP_ALEFCC) $(INCDIR)/alef $(BOOTSTRAP_ALEFC)

# AST -> Alef IR lowering: golden dumps (tests/ir/) and a verifier sweep
# over tests/native, tests/c99 and samples (alefc -d R).
test-ir: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_ir_tests
	@$(TOOLSBUILD)/run_ir_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(CC)

test-data-model: $(BOOTSTRAP_ALEFCC) $(TOOLSBUILD)/run_data_model_tests
	@$(TOOLSBUILD)/run_data_model_tests $(BOOTSTRAP_ALEFCC) $(INCDIR)/alef

# Opt-in because it exercises real CP/M execution under emulation
# (tools/cpm/), unlike every other default `make test` target here.
# $(BUILDDIR)/cpm: built straight from tools/cpm/cpm.c, not via that
# directory's own Makefile - same reasoning as $(BOOTSTRAP_ALEFC) above,
# one standalone C file needs no recursive make of its own.
$(BUILDDIR)/cpm: tools/cpm/cpm.c $(wildcard tools/cpm/*.h) | $(BUILDDIR)
	$(CC) -std=c89 -Wall -g tools/cpm/cpm.c -o $@

# Target soft-runtimes live under runtime/{bare,cpm}/…, not under
# alef-cc/backend/ — backends emit calls; archives stay on-demand.
# alef-ld's lazy archive resolution (see alef-ld/link.c) then links in
# only whichever of these a given z80 binary actually calls into, e.g.
# leaving the IEEE754 soft-float members (rtsoft_fbits, rtsoft_d*) out
# of a binary that never uses `double`. Real savings on a 64KB target:
# a plain-int program that used to always pay ~12KB for the entire
# runtime now pays only for what it calls (see tests/native/arith.l -
# no `long`/`double` at all - down to under 100 bytes).
Z80RTSOFTDIR := runtime/bare/z80
Z80RTSOFTSRC := $(addprefix $(Z80RTSOFTDIR)/,rtsoft_data.l rtsoft_bits.l rtsoft_long.l rtsoft_fbits.l \
	rtsoft_dcmp.l rtsoft_dconv.l rtsoft_dmul.l rtsoft_dadd.l rtsoft_ddiv.l)
# Members a processor may replace with its own runtime/bare/<cpu>/<m>.s
# (its hardware multiply/divide), else its parent's, else the generic .l
# here - the same inheritance as isa/tables and alef-cc/backend.
Z80RTSOFTMEMBERS := rtsoft_data rtsoft_bits rtsoft_frame rtsoft_ladd rtsoft_lcmp rtsoft_long rtsoft_mul rtsoft_udiv rtsoft_div16 rtsoft_mul16 rtsoft_enter rtsoft_enterr rtsoft_fbits rtsoft_dcmp \
	rtsoft_dconv rtsoft_fconv rtsoft_dmul rtsoft_dadd rtsoft_ddiv
Z80PARENT_z80 := 8080
Z80PARENT_z180 := z80
Z80PARENT_ez80 := z180
Z80PARENT_r800 := z80
Z80PARENT_z280 := z80
Z80RTDIRS = $(1) $(if $(Z80PARENT_$(1)),$(call Z80RTDIRS,$(Z80PARENT_$(1))))
Z80RTMEMBER = $(firstword $(wildcard $(foreach d,$(call Z80RTDIRS,$(1)),runtime/bare/$(d)/$(2).s)) $(Z80RTSOFTDIR)/$(2).l)
Z80RTSOURCES = $(foreach m,$(Z80RTSOFTMEMBERS),$(call Z80RTMEMBER,$(1),$(m)))

# One archive pair per processor, each object built with that
# processor's -march= into its own directory (build/rt-<cpu>/).
define Z80FAMILY_RUNTIME
$(BUILDDIR)/rtsoft-$(1).a: $(call Z80RTSOURCES,$(1)) $(Z80RTSOFTDIR)/rtsoft_bits.h $(Z80RTSOFTDIR)/rtsoft_float.h $(BOOTSTRAP_ALEFC)
	@rm -f $$@
	@mkdir -p $(BUILDDIR)/rt-$(1)
	@for f in $(call Z80RTSOURCES,$(1)); do \
		o=$(BUILDDIR)/rt-$(1)/$$$$(basename $$$${f%.*}).o; \
		$(BOOTSTRAP_ALEFC) -6 -march=$(1) -c -o $$$$o $$$$f || exit 1; \
	done
	ar rcs $$@ $(addprefix $(BUILDDIR)/rt-$(1)/,$(addsuffix .o,$(Z80RTSOFTMEMBERS)))

# CP/M console runtime (print/fprint/sprint/snprint over BDOS). Only for
# <cpu>-cpm, never the bare package (runtime/bare/ has no BDOS). alefc
# adds it, with rtsoft-<cpu>.a, to every hosted link for that processor.
$(BUILDDIR)/libcpm-$(1).a: $(Z80CPMSRC)/rtcpm.l $(Z80CPMSRC)/rtcpm_flt.l $(call Z80BDOS,$(1)) $(BOOTSTRAP_ALEFC)
	@rm -f $$@
	@mkdir -p $(BUILDDIR)/rt-$(1)
	$(BOOTSTRAP_ALEFC) -6 -march=$(1) -c -o $(BUILDDIR)/rt-$(1)/rtcpm_bdos.o $(call Z80BDOS,$(1))
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -march=$(1) -c -o $(BUILDDIR)/rt-$(1)/rtcpm.o $(Z80CPMSRC)/rtcpm.l
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -march=$(1) -c -o $(BUILDDIR)/rt-$(1)/rtcpm_flt.o $(Z80CPMSRC)/rtcpm_flt.l
	ar rcs $$@ $(BUILDDIR)/rt-$(1)/rtcpm_bdos.o $(BUILDDIR)/rt-$(1)/rtcpm.o $(BUILDDIR)/rt-$(1)/rtcpm_flt.o

# The C library (alef/libc, the family's data model - ARCH=z80 - in this
# processor's code), CP/M and bare: the libc tree's own make decides what
# is out of date.
$(BUILDDIR)/libc-$(1).a: $(BOOTSTRAP_ALEFC) $(BOOTSTRAP_ALEFCC) $(BUILDDIR)/alef-as FORCE
	@$$(MAKE) -s --no-print-directory -C libc $(call Z80LIBCVARS,$(1),cpm) all
	@cmp -s $(BUILDDIR)/libc/$(1)-cpm/libc.a $$@ || cp $(BUILDDIR)/libc/$(1)-cpm/libc.a $$@
$(BUILDDIR)/libc-$(1)-bare.a: $(BOOTSTRAP_ALEFC) $(BOOTSTRAP_ALEFCC) $(BUILDDIR)/alef-as FORCE
	@$$(MAKE) -s --no-print-directory -C libc $(call Z80LIBCVARS,$(1),bare) all
	@cmp -s $(BUILDDIR)/libc/$(1)-bare/libc.a $$@ || cp $(BUILDDIR)/libc/$(1)-bare/libc.a $$@
# The product's C headers (alef/libc for ARCH=z80), staged where alefc
# looks for them: build/targets/<product>/include, installed as
# lib/alef/targets/<product>/include. C sources for the product then
# compile against them without ALEF_SYSINC.
$(BUILDDIR)/targets/$(1)-cpm/include/stdio.h: $(BUILDDIR)/libc-$(1).a $(LIBCHEADERS)
	@rm -rf $(BUILDDIR)/targets/$(1)-cpm/include
	@$$(MAKE) -s --no-print-directory -C libc $(call Z80LIBCVARS,$(1),cpm) DESTDIR= includedir=$(abspath $(BUILDDIR))/targets/$(1)-cpm/include install-headers
$(BUILDDIR)/targets/$(1)-bare/include/stdio.h: $(BUILDDIR)/libc-$(1)-bare.a $(LIBCHEADERS)
	@rm -rf $(BUILDDIR)/targets/$(1)-bare/include
	@$$(MAKE) -s --no-print-directory -C libc $(call Z80LIBCVARS,$(1),bare) DESTDIR= includedir=$(abspath $(BUILDDIR))/targets/$(1)-bare/include install-headers
endef
LIBCHEADERS := $(wildcard libc/include/*.h libc/arch/generic/bits/* libc/arch/z80/bits/*)
Z80LIBCVARS = ARCH=z80 PLATFORM=$(2) LIBC_MARCH=$(1) \
	ALEFC=$(abspath $(BOOTSTRAP_ALEFC)) ALEFAS=$(abspath $(BUILDDIR)/alef-as) \
	LIBC_TOOLDEPS="$(abspath $(BOOTSTRAP_ALEFCC) $(BUILDDIR)/alef-as)" \
	BUILD_DIR=$(abspath $(BUILDDIR))/libc/$(1)-$(2)
Z80CPMSRC := runtime/cpm/z80
# the BDOS glue in assembly: the 8080's own, the Z80's for its descendants
Z80BDOS = $(if $(filter 8080,$(1)),runtime/cpm/8080,$(Z80CPMSRC))/rtcpm_bdos.s
$(foreach c,$(Z80FAMILY_LIBCPUS),$(eval $(call Z80FAMILY_RUNTIME,$(c))))

# libalef, portable (runtime/alef): Alef's proc/task/chan/alt/par as
# coroutines, for the Z80 family and RISC-V. The runtime (one member
# per entry point group, so a program links only what it uses),
# heap.c (malloc/free) and a heap region are C; the context switch
# (ctx.s) is per architecture, found through the processor's ancestors
# like the soft runtime; the console/exit hooks are per platform.
ALEFRTDIR := runtime/alef
ALEFRTMEMBER = $(firstword $(wildcard $(foreach d,$(call Z80RTDIRS,$(1)),$(ALEFRTDIR)/$(d)/$(2))))
# $(1) -march, $(2) archive, $(3) object dir, $(4) sources
define ALEF_RUNTIME
$(BUILDDIR)/$(2): $(4) $(ALEFRTDIR)/rt.h $(ALEFRTDIR)/heap.h $(BOOTSTRAP_ALEFC)
	@rm -f $$@
	@mkdir -p $(BUILDDIR)/$(3)
	@for f in $(4); do \
		o=$(BUILDDIR)/$(3)/$$$$(basename $$$${f%.*}).o; \
		case $$$$f in *.c) n=-nostdinc;; *) n=;; esac; \
		ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -march=$(1) $$$$n -c -o $$$$o $$$$f || exit 1; \
	done
	ar rcs $$@ $$(addprefix $(BUILDDIR)/$(3)/,$$(addsuffix .o,$$(basename $$(notdir $(4)))))
endef
ALEFRTCOMMON := $(addprefix $(ALEFRTDIR)/,sched.c chan.c chanint.c chanlint.c chanflt.c \
	chanmem.c alt.c par.c lock.c lockadt.c sleep.c exits.c check.c heap.c) libalef/std/ref.l libalef/std/rwlock.l
# memmove: a processor's own (mem.s, block instructions) or the C one
ALEFRTMEM = $(or $(call ALEFRTMEMBER,$(1),mem.s),$(ALEFRTDIR)/mem.c)
$(foreach c,$(Z80FAMILY_LIBCPUS),$(eval $(call ALEF_RUNTIME,$(c),libalef-$(c).a,alef-$(c)-cpm,\
	$(ALEFRTCOMMON) $(call ALEFRTMEM,$(c)) $(ALEFRTDIR)/alloc2.c $(ALEFRTDIR)/heapsp.c $(call ALEFRTMEMBER,$(c),ctx.s) $(call ALEFRTMEMBER,$(c),cpm.c))))
$(foreach c,$(Z80FAMILY_LIBCPUS),$(eval $(call ALEF_RUNTIME,$(c),libalef-$(c)-bare.a,alef-$(c)-bare,\
	$(ALEFRTCOMMON) $(call ALEFRTMEM,$(c)) $(ALEFRTDIR)/alloc2.c $(ALEFRTDIR)/heapsp.c $(call ALEFRTMEMBER,$(c),ctx.s) $(call ALEFRTMEMBER,$(c),bare.s))))
$(eval $(call ALEF_RUNTIME,riscv64,libalef-riscv64.a,alef-riscv64-linux,\
	$(ALEFRTCOMMON) $(ALEFRTDIR)/mem.c $(ALEFRTDIR)/riscv64/ctx.s $(ALEFRTDIR)/riscv64/cs.c $(ALEFRTDIR)/riscv64/linux.s))
$(eval $(call ALEF_RUNTIME,riscv64,libalef-riscv64-bare.a,alef-riscv64-bare,\
	$(ALEFRTCOMMON) $(ALEFRTDIR)/mem.c $(ALEFRTDIR)/heapsp.c $(ALEFRTDIR)/riscv64/ctx.s $(ALEFRTDIR)/riscv64/cs.c $(ALEFRTDIR)/riscv64/bare.s))
ALEFRTLIBS := $(foreach c,$(Z80FAMILY_LIBCPUS),$(BUILDDIR)/libalef-$(c).a $(BUILDDIR)/libalef-$(c)-bare.a) \
	$(BUILDDIR)/libalef-riscv64.a $(BUILDDIR)/libalef-riscv64-bare.a

# Freestanding builds for x86_64, riscv64 and z80 (bare: rtsoft only).
# check_layout: host C helper — $(CC) only, no wc/od/hex.
$(BUILDDIR)/check_layout: $(TESTDIR)/bare/check_layout.c | $(BUILDDIR)
	$(CC) -std=c99 -Wall -O2 -o $@ $(TESTDIR)/bare/check_layout.c

# Z80-family cpus (docs/en/design/z80-family-cpus.md). Cross-checked against next80's
# n80 assembler when N80= (or `n80` on PATH) names it.
# Each processor is checked from its own directory, tests/cpus/<cpu>/
# (encodings, rejects, programs run under cpm -m <cpu>); test-cpu-<cpu>
# runs one of them.
CPUTESTDEPS := $(BOOTSTRAP_ALEFC) $(foreach c,$(Z80FAMILY_LIBCPUS),$(BUILDDIR)/rtsoft-$(c).a $(BUILDDIR)/libcpm-$(c).a $(BUILDDIR)/libalef-$(c).a) \
	$(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld $(BUILDDIR)/cpm $(TOOLSBUILD)/run_cpu_tests
test-cpus: $(CPUTESTDEPS)
	@$(TOOLSBUILD)/run_cpu_tests $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld $(or $(CPM),$(BUILDDIR)/cpm) $(BOOTSTRAP_ALEFC) $(TESTDIR)/cpus $(or $(N80),n80)

$(addprefix test-cpu-,$(Z80FAMILY)): test-cpu-%: $(CPUTESTDEPS)
	@$(TOOLSBUILD)/run_cpu_tests $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld $(or $(CPM),$(BUILDDIR)/cpm) $(BOOTSTRAP_ALEFC) $(TESTDIR)/cpus $(or $(N80),n80) $*

# RISC-V encodings and rejects, from tests/cpus/riscv64 (no program to run:
# that is test-riscv64-native).
test-riscv64-encodings: $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld $(TOOLSBUILD)/run_cpu_tests
	@$(TOOLSBUILD)/run_cpu_tests $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld - - $(TESTDIR)/cpus - riscv64
.PHONY: test-riscv64-encodings

# The same for x86-64.
test-x86_64-encodings: $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld $(TOOLSBUILD)/run_cpu_tests
	@$(TOOLSBUILD)/run_cpu_tests $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld - - $(TESTDIR)/cpus - x86_64
.PHONY: test-x86_64-encodings

test-bare: $(BOOTSTRAP_ALEFC) $(BUILDDIR)/cpm $(foreach c,$(Z80FAMILY_LIBCPUS),$(BUILDDIR)/rtsoft-$(c).a $(BUILDDIR)/libalef-$(c)-bare.a $(BUILDDIR)/libc-$(c)-bare.a) $(BUILDDIR)/check_layout $(TOOLSBUILD)/run_bare_tests
	@$(TOOLSBUILD)/run_bare_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(or $(CPM),$(BUILDDIR)/cpm) $(or $(QEMU_RISCV64),qemu-riscv64) $(or $(QEMU_X86_64),qemu-x86_64) $(BUILDDIR)/check_layout

test-target-print: $(BOOTSTRAP_ALEFC) $(TOOLSBUILD)/run_target_print_tests
	@$(TOOLSBUILD)/run_target_print_tests $(BOOTSTRAP_ALEFC)

$(BUILDDIR)/check_sysroot: $(TESTDIR)/bare/check_sysroot.c | $(BUILDDIR)
	$(CC) -std=c99 -Wall -O2 -o $@ $(TESTDIR)/bare/check_sysroot.c

$(BUILDDIR)/check_install_filter: $(TESTDIR)/bare/check_install_filter.c | $(BUILDDIR)
	$(CC) -std=c99 -Wall -O2 -o $@ $(TESTDIR)/bare/check_install_filter.c

# Stage target sysroots under build/ and verify bare ≠ cpm paths.
test-sysroot: $(BUILDDIR)/check_sysroot $(TOOLSBUILD)/run_sysroot_tests
	@rm -rf $(BUILDDIR)/stage-sysroot
	@$(MAKE) --no-print-directory ALEF_TARGETS=all install-target-sysroots \
		BUILDDIR=$(abspath $(BUILDDIR))/sysroot-all \
		DESTDIR=$(abspath $(BUILDDIR)/stage-sysroot) PREFIX=/usr/local
	@$(TOOLSBUILD)/run_sysroot_tests $(BUILDDIR)/check_sysroot \
		$(abspath $(BUILDDIR)/stage-sysroot)/usr/local/lib/alef

# Slim package: ALEF_TARGETS=z80-bare must not ship cpm/linux/host dynlib.
# Another configuration builds in a directory of its own: sharing this one
# would race the parent make's objects under -j.
test-install-filter: $(BUILDDIR)/check_install_filter $(BUILDDIR)/check_toolchain_conf $(TOOLSBUILD)/run_install_filter_tests
	@rm -rf $(BUILDDIR)/stage-filter
	@$(MAKE) --no-print-directory ALEF_TARGETS=z80-bare install-target-sysroots \
		BUILDDIR=$(abspath $(BUILDDIR))/filter-z80-bare \
		DESTDIR=$(abspath $(BUILDDIR)/stage-filter) PREFIX=/usr/local
	@$(MAKE) --no-print-directory ALEF_TARGETS=z80-bare install-optional-runtimes \
		BUILDDIR=$(abspath $(BUILDDIR))/filter-z80-bare \
		DESTDIR=$(abspath $(BUILDDIR)/stage-filter) PREFIX=/usr/local
	@$(TOOLSBUILD)/run_install_filter_tests $(BUILDDIR)/check_install_filter \
		$(BUILDDIR)/check_toolchain_conf \
		$(abspath $(BUILDDIR)/stage-filter)/usr/local

$(BUILDDIR)/check_toolchain_conf: $(TESTDIR)/bare/check_toolchain_conf.c | $(BUILDDIR)
	$(CC) -std=c99 -Wall -O2 -o $@ $(TESTDIR)/bare/check_toolchain_conf.c

# Canonical ALEF_TARGETS configs: resolve + toolchain.conf + install flags.
test-target-matrix: $(BUILDDIR)/check_toolchain_conf $(TOOLSBUILD)/run_target_matrix
	+@$(TOOLSBUILD)/run_target_matrix $(abspath .) $(BUILDDIR)/check_toolchain_conf \
		$(abspath $(BUILDDIR)/stage-matrix)

$(BUILDDIR)/check_arch_objs: $(TESTDIR)/bare/check_arch_objs.c | $(BUILDDIR)
	$(CC) -std=c99 -Wall -O2 -o $@ $(TESTDIR)/bare/check_arch_objs.c

$(BUILDDIR)/check_tool_size: $(TESTDIR)/bare/check_tool_size.c | $(BUILDDIR)
	$(CC) -std=c99 -Wall -O2 -o $@ $(TESTDIR)/bare/check_tool_size.c

# Slim z80-bare: no other-arch objects; alef-cc smaller than ALEF_TARGETS=all.
test-size-gates: $(BUILDDIR)/check_arch_objs $(BUILDDIR)/check_tool_size $(BOOTSTRAP_ALEFCC) $(TOOLSBUILD)/run_size_gates
	+@$(TOOLSBUILD)/run_size_gates $(abspath .) $(BUILDDIR)/check_arch_objs \
		$(BUILDDIR)/check_tool_size $(abspath $(BUILDDIR))

# Suite aliases (product-oriented names).
test-bare-z80 test-bare-amd64 test-bare-riscv64: test-bare
test-z80-cpm: test-z80-native
test-amd64-linux: test-native
test-riscv64-linux: test-riscv64-native

# The suite again for every other processor the Z80 code generator
# supports (docs/en/design/z80-family-cpus.md): built for its own product <cpu>-cpm,
# with its own runtimes, run under `cpm -m <cpu>`.
Z80_TEST_CPUS := 8080 z180 ez80 r800 z280

test-z80-native: $(BOOTSTRAP_ALEFC) $(BUILDDIR)/cpm $(foreach c,$(Z80FAMILY_LIBCPUS),$(BUILDDIR)/rtsoft-$(c).a $(BUILDDIR)/libcpm-$(c).a $(BUILDDIR)/libalef-$(c).a $(BUILDDIR)/libc-$(c).a) $(TOOLSBUILD)/run_z80_native_tests
	+@$(TOOLSBUILD)/run_z80_native_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(or $(CPM),$(BUILDDIR)/cpm) $(BUILDDIR)/rtsoft-z80.a
	+@for cpu in $(Z80_TEST_CPUS); do \
		$(TOOLSBUILD)/run_z80_native_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef \
			$(or $(CPM),$(BUILDDIR)/cpm) $(BUILDDIR)/rtsoft-$$cpu.a $$cpu || exit 1; \
	done

# Opt-in because execution needs qemu-riscv64 (real RV64I user-mode
# emulation, unlike Z80/CP-M's bare-metal-only situation - this
# produces a real ELF `alef-ld -march=riscv64` can already link
# unchanged, no --format=bin/no sibling emulator repo needed).
test-riscv64-native: $(BOOTSTRAP_ALEFC) $(BUILDDIR)/libalef-riscv64.a $(TOOLSBUILD)/run_riscv64_native_tests
	@$(TOOLSBUILD)/run_riscv64_native_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(or $(QEMU_RISCV64),qemu-riscv64)

# See tests/objmode/: alefc -6 relocatable objects.
test-object: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_object_tests
	@$(TOOLSBUILD)/run_object_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG)

# See tests/link/: alef-ld linking separately-compiled .o / archives.
test-elf-input: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_elf_input_tests
	@$(TOOLSBUILD)/run_elf_input_tests $(BOOTSTRAP_ALEFC)

.PHONY: test-elf-input

test-link: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(BUILDDIR)/alef-ld $(TOOLSBUILD)/run_link_tests
	@$(TOOLSBUILD)/run_link_tests $(BOOTSTRAP_ALEFC) $(BUILDDIR)/alef-ld $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG)

# alefc as a drop-in `cc`: gcc-style flags, -c naming, -l/-L, -M*, -E, ALEFC_FLAGS.
test-driver: $(BOOTSTRAP_ALEFC) $(BOOTSTRAP_ALEFCC) $(HOSTEDRT) $(TOOLSBUILD)/run_driver_tests
	@$(TOOLSBUILD)/run_driver_tests $(BOOTSTRAP_ALEFC)

# Stage install-alef-libc (DESTDIR) and compile/link against the sysroot.
test-alef-libc: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_alef_libc_test
	+@$(TOOLSBUILD)/run_alef_libc_test $(BOOTSTRAP_ALEFC) $(INCDIR)/alef

test-c99: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_c99_tests
	@$(TOOLSBUILD)/run_c99_tests $(BOOTSTRAP_ALEFC)

test-libm: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_libm_test
	+@$(TOOLSBUILD)/run_libm_test $(abspath $(BOOTSTRAP_ALEFC)) $(abspath libc)

test-libposix: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_libposix_test
	+@$(TOOLSBUILD)/run_libposix_test $(abspath $(BOOTSTRAP_ALEFC)) $(abspath libc)

test-libc-asm: $(BUILDDIR)/alef-as $(TOOLSBUILD)/run_libc_asm_tests
	@$(TOOLSBUILD)/run_libc_asm_tests $(BUILDDIR)/alef-as libc

test-native-diag: $(BOOTSTRAP_ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_native_diag_tests
	@$(TOOLSBUILD)/run_native_diag_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG)

# Keep isa/tables/x86_64.tab in sync with alef-cc/backend/amd64/six.h.
check-six-coverage: $(CHECK_SIX_COVERAGE)
	@$(CHECK_SIX_COVERAGE) $(abspath .)

# Compare the code of two x86-64 executables (see tools/compare_codegen/):
#   make compare-codegen ALEF_BIN=prog-alef REF_BIN=prog-gcc FUNCS="main f"
compare-codegen: $(COMPARE_CODEGEN)
	@test -n "$(ALEF_BIN)" -a -n "$(REF_BIN)" || { echo "usage: make compare-codegen ALEF_BIN=… REF_BIN=… [FUNCS=…] [CMP_OUT=dir]"; exit 2; }
	@$(COMPARE_CODEGEN) $(if $(CMP_OUT),-o $(CMP_OUT)) $(ALEF_BIN) $(REF_BIN) $(FUNCS)

# Suites selected by the current ALEF_TARGETS resolution.
# A recipe whose test runner calls make itself (run_target_matrix,
# run_size_gates, run_z80_native_tests, run_alef_libc_test,
# run_libm_test, run_libposix_test) starts with `+`: make then treats
# it as a recursive make and shares its job slots with it.
TEST_ALWAYS := test-architecture test-ir check-six-coverage test-target-print test-sysroot test-install-filter test-target-matrix test-size-gates test-data-model test-alef-libc test-c99 test-libm test-libc-asm test-libposix test-tab2c

test-architecture: $(CHECK_COMPILER_ARCHITECTURE)
	@$(CHECK_COMPILER_ARCHITECTURE) $(abspath .)
TEST_SELECTED :=
ifneq ($(filter amd64,$(ALEF_RESOLVED_ARCHES)),)
TEST_SELECTED += test-x86_64-encodings test-elf-input test-driver test-samples test-syntax test-stress test-units test-fuzz test-native-samples test-stdlib test-libc-c test-pipeline-parity test-native test-switch-lowering test-native-diag test-object test-link
endif
ifneq ($(filter z80,$(ALEF_RESOLVED_ARCHES)),)
TEST_SELECTED += test-bare test-z80-native test-cpus
endif
# skipped (not failed) where qemu-riscv64 is missing
ifneq ($(filter riscv64,$(ALEF_RESOLVED_ARCHES)),)
TEST_SELECTED += test-riscv64-native test-riscv64-encodings
endif

test: $(TESTBINS) $(TEST_ALWAYS) $(TEST_SELECTED)
	@status=0; \
	for bin in $(TESTBINS); do \
		echo "-- $$bin"; \
		"$$bin" || status=1; \
	done; \
	exit $$status

# Same tests/unit/test_*.c unit binaries and tests/native*, tests/objmode,
# tests/link .l suites `test` already runs, just under valgrind's
# memcheck instead of running directly - `--trace-children=yes` also
# catches alef-cc/alef-as/alef-ld, spawned as separate processes via
# system() from the alefc driver (alefc/main.c) for every .l
# compile, not only the alefc process valgrind starts directly.
# test-samples isn't included: its own pattern rule invokes
# $(BOOTSTRAP_ALEFC) straight from Make, with no single script-level
# seam to swap in a wrapped alefc the way the four shell-driven suites
# below already provide.
#
# `--leak-check=no`, deliberately: every one of these binaries (this
# whole compiler included - atinfo()'s own note in decl.c has the
# general story) allocates its AST/symbol-table/codegen state in a
# process-lifetime arena and never calls free() on any of it, on
# purpose - a real, one-shot CLI process, not a long-lived server.
# Leak-checking that would just relearn the same by-design fact on
# every single run, drowning out the memory-SAFETY bugs (invalid
# reads/writes, use of uninitialized values, use-after-free) this
# target actually exists to catch - `six_object()`'s own note (native.c)
# is exactly such a bug, found via this target's first real run: six
# multi-hundred-KB buffers as plain C automatics overflowed valgrind's
# own smaller default stack, corrupting the rest of that function's
# frame.
# `--trace-children-skip=*/ldconfig`: alef-ld (link.c) shells out to
# the system's own real `ldconfig -p` to locate shared libraries for
# every real link this target runs (test-link's whole suite) - a
# distro-shipped binary this project doesn't own or ship, riddled with
# its own pre-existing "uninitialised value" findings unrelated to
# anything here, AND (confirmed directly) the single slowest thing in
# this whole target by a wide margin - tracing into it turned one
# ordinary link from under a second into over two minutes. Skipping it
# by name keeps this target's own signal (alefc/alef-cc/alef-as/alef-ld
# only) fast and free of noise from a tool this project has no way to
# fix anyway. The host C compiler (`cc`) is skipped for the same
# reason: test_shared links libraries with it, and a distribution's
# compiler may report "uninitialised value" errors of its own (Ubuntu
# 24.04's does); skipping the driver leaves the programs it runs
# untraced too.
#
# ALEF_TEST_SKIP_OVERFLOW=1: test_task_runtime's deliberate guard-page
# overflow is a SIGSEGV valgrind cannot let the program recover from
# (valgrind-runtime sets it too). ALEF_TEST_NO_ASLR=1: valgrind loads
# every program at the same address, so test_pcrel cannot see ASLR
# move a PIE.
#
# `DEBUGINFOD_TIMEOUT=3`: real, confirmed cascading failure, unrelated
# to anything this project's own compiler does - valgrind's startup
# needs SOME source of debug symbols for this machine's own glibc
# (`ld-linux-x86-64.so.2`, a locally-built, unpackaged git snapshot -
# `pacman -Qi glibc` here reports a plain version string with no
# matching upstream release at all) to satisfy one MANDATORY function
# redirection (`memcmp`) it insists on before it will run anything at
# all - `--enable-debuginfod=no` outright (tried first, reverted) means
# no source for that ever again, so EVERY SINGLE invocation of this
# target's own wrapped alefc (test binaries included) fails immediately
# with "Fatal error at startup: ... cannot be set up ... Cannot
# continue", not merely slow. The real, singular cost is elfutils' own
# debuginfod client (queried automatically because $DEBUGINFOD_URLS is
# set system-wide, pointing at Arch's real debuginfod server) taking a
# genuine 60s per query to confirm this exact glibc build's own
# build-id truly has no match anywhere upstream (confirmed directly,
# `time debuginfod-find debuginfo <build-id>`: exactly 60s, real
# network round-trips the whole time, not a hang) before it lets
# valgrind fall back and continue anyway - coincidentally the *exact*
# same 60s this target's own ALEFC_TIMEOUT (run_native_tests) allows
# per compile, so whichever test's alefc/alef-cc/alef-as/alef-ld
# process happened to be the one repeating that lookup (the client's
# own negative-result cache goes stale and re-validates periodically,
# not just once per whole run) lost its entire budget to this alone,
# surfacing as an unrelated-looking "alefc -6 TIMED OUT". Capping the
# CLIENT's own per-query budget (elfutils' own real, documented env var
# - not a valgrind flag) to a few seconds keeps the fallback this
# target's own startup genuinely needs, while bounding the worst case
# to a small fraction of ALEFC_TIMEOUT instead of consuming the whole
# budget outright.
VALGRIND := env DEBUGINFOD_TIMEOUT=3 valgrind --quiet --error-exitcode=97 --leak-check=no --track-origins=yes --trace-children=yes --trace-children-skip=*/ldconfig,*/cc

valgrind: $(TESTBINS) $(BOOTSTRAP_ALEFC) $(BUILDDIR)/alef-ld $(HOSTEDRT) $(TOOLSBUILD)/run_native_tests $(TOOLSBUILD)/run_native_diag_tests $(TOOLSBUILD)/run_object_tests $(TOOLSBUILD)/run_link_tests
	@status=0; \
	for bin in $(TESTBINS); do \
		echo "-- $$bin"; \
		ALEF_TEST_SKIP_OVERFLOW=1 ALEF_TEST_NO_ASLR=1 $(VALGRIND) "$$bin" || status=1; \
	done; \
	printf '#!/bin/sh\nexec $(VALGRIND) %s "$$@"\n' "$(abspath $(BOOTSTRAP_ALEFC))" > $(BUILDDIR)/alefc-valgrind; \
	chmod +x $(BUILDDIR)/alefc-valgrind; \
	ALEFC_TIMEOUT=60 $(TOOLSBUILD)/run_native_tests $(BUILDDIR)/alefc-valgrind $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG) || status=1; \
	$(TOOLSBUILD)/run_native_diag_tests $(BUILDDIR)/alefc-valgrind $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG) || status=1; \
	$(TOOLSBUILD)/run_object_tests $(BUILDDIR)/alefc-valgrind $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG) || status=1; \
	$(TOOLSBUILD)/run_link_tests $(BUILDDIR)/alefc-valgrind $(BUILDDIR)/alef-ld $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG) || status=1; \
	exit $$status

$(SAMPLESBUILDDIR):
	mkdir -p $@

# alefc writes wherever -o says (main.c's compile()), so this needs
# no basename/CWD juggling the way running alefc without -o would.
# ALEFINC (see main.c's own port note) points every sample's
# `#include <alef.h>` at this tree's real one - the same variable
# The alefc driver and these build recipes export this for alef-cc.
$(SAMPLESBUILDDIR)/%.c: $(SAMPLESDIR)/%.l $(BOOTSTRAP_ALEFC) | $(SAMPLESBUILDDIR)
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $@ $<

$(SAMPLESBUILDDIR)/%: $(SAMPLESBUILDDIR)/%.c $(RUNTIMELIB) $(LIBSTD) | $(SAMPLESBUILDDIR)
	$(CC) $(SAMPLECFLAGS) $< $(LIBSTD) $(RUNTIMELIB) -o $@

$(SYNTAXBUILDDIR):
	mkdir -p $@

$(SYNTAXBUILDDIR)/%.c: $(SYNTAXDIR)/%.l $(BOOTSTRAP_ALEFC) | $(SYNTAXBUILDDIR)
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $@ $<

$(SYNTAXBUILDDIR)/%: $(SYNTAXBUILDDIR)/%.c $(RUNTIMELIB) $(LIBSTD) | $(SYNTAXBUILDDIR)
	$(CC) $(SAMPLECFLAGS) $< $(LIBSTD) $(RUNTIMELIB) -o $@

$(LIBBUILDDIR):
	mkdir -p $@

# Same alefc -> .c -> cc -> .o pipeline as samples/, just archived
# instead of linked into a standalone binary - see the corresponding component.
$(LIBBUILDDIR)/%.c: $(LIBDIR)/%.l $(BOOTSTRAP_ALEFC) | $(LIBBUILDDIR)
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $@ $<

$(LIBBUILDDIR)/%.o: $(LIBBUILDDIR)/%.c | $(LIBBUILDDIR)
	$(CC) $(SAMPLECFLAGS) -c $< -o $@

$(LIBSTD): $(LIBOBJS) | $(BUILDDIR)
	ar rcs $@ $(LIBOBJS)

# Native amd64 objects of libalef/std/*.l (obj6), for alefc -6 linking.
# -fPIE: the same archive then links into fixed-address, PIE and
# static-PIE programs alike.
$(LIBBUILDDIR)/%6.o: $(LIBDIR)/%.l $(BOOTSTRAP_ALEFC) | $(LIBBUILDDIR)
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -fPIE -c -o $@ $<

$(LIBSTD6): $(LIBOBJS6) | $(BUILDDIR)
	ar rcs $@ $(LIBOBJS6)

# See tools/testrun/run_samples_tests.c for how expected output is matched
# (verbatim, or order-independent for the two samples - alt/task
# scheduling - whose thread interleaving isn't deterministic).
test-samples: $(SAMPLEBINS) $(TOOLSBUILD)/run_samples_tests
	@$(TOOLSBUILD)/run_samples_tests $(SAMPLESBUILDDIR) $(SAMPLESDIR)/expected

test-syntax: $(SYNTAXBINS) $(TOOLSBUILD)/run_samples_tests
	@$(TOOLSBUILD)/run_samples_tests $(SYNTAXBUILDDIR) $(SYNTAXDIR)/expected

$(STRESSBUILDDIR) $(TSANDIR)/rt $(TSANDIR)/lib $(TSANDIR)/stress:
	mkdir -p $@

$(STRESSBUILDDIR)/%.c: $(STRESSDIR)/%.l $(BOOTSTRAP_ALEFC) | $(STRESSBUILDDIR)
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $@ $<

$(STRESSBUILDDIR)/%: $(STRESSBUILDDIR)/%.c $(RUNTIMELIB) $(LIBSTD) | $(STRESSBUILDDIR)
	$(CC) $(SAMPLECFLAGS) $< $(LIBSTD) $(RUNTIMELIB) -o $@

# Differential fuzzing: random well-defined programs through both
# backends (tools/testrun/run_fuzz.c); failing programs, minimised, land
# in build/fuzz/. FUZZ_SEED/FUZZ_N pick the range; test-fuzz is a short
# fixed run, fuzz a long one to leave going.
FUZZ_SEED ?= 1
FUZZ_N    ?= 2000
FUZZDEPS  := $(BOOTSTRAP_ALEFC) $(RUNTIMELIB) $(LIBSTD) $(RUNTIMESOLIB) $(LIBSTD6) $(TOOLSBUILD)/run_fuzz
test-fuzz: $(FUZZDEPS)
	@mkdir -p $(BUILDDIR)/fuzz
	@$(TOOLSBUILD)/run_fuzz $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(RUNTIMEINCDIR) $(LIBSTD) $(RUNTIMELIB) $(BUILDDIR)/fuzz 1 100

fuzz: $(FUZZDEPS)
	@mkdir -p $(BUILDDIR)/fuzz
	@$(TOOLSBUILD)/run_fuzz $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(RUNTIMEINCDIR) $(LIBSTD) $(RUNTIMELIB) $(BUILDDIR)/fuzz $(FUZZ_SEED) $(FUZZ_N)

# Soak: tests/stress/kvserver.l (a key-value server under load, every
# reply checked) run for SOAK_SECONDS through both backends at once
# (tools/testrun/run_soak.c); each fails if a reply was wrong or its
# memory kept growing. The binaries are copies, statically linked, so
# rebuilding the tree during a long run leaves them alone.
SOAK_SECONDS ?= 600
SOAKDIR      := $(BUILDDIR)/soak
soak: $(STRESSBUILDDIR)/kvserver $(RUNTIMELIB6) $(LIBSTD6) $(TOOLSBUILD)/run_soak
	@mkdir -p $(SOAKDIR)
	cp $(STRESSBUILDDIR)/kvserver $(SOAKDIR)/kvserver-c
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -static -o $(SOAKDIR)/kvserver-6 $(STRESSDIR)/kvserver.l
	@$(TOOLSBUILD)/run_soak $(SOAK_SECONDS) $(SOAKDIR) $(SOAKDIR)/kvserver-c $(SOAKDIR)/kvserver-6

# tests/multi-unit/<case>/: several .l files forming one program, built by
# both backends (per-unit C files linked together, and alefc -6 with all
# units at once) - what only shows across compilation units.
test-units: $(BOOTSTRAP_ALEFC) $(RUNTIMELIB) $(LIBSTD) $(RUNTIMESOLIB) $(LIBSTD6) $(TOOLSBUILD)/run_unit_tests
	@$(TOOLSBUILD)/run_unit_tests $(BOOTSTRAP_ALEFC) $(INCDIR)/alef $(RUNTIMEINCDIR) $(LIBSTD) $(RUNTIMELIB) $(TESTDIR)/multi-unit

test-stress: $(STRESSBINS) $(TOOLSBUILD)/run_stress_tests
	@$(TOOLSBUILD)/run_stress_tests $(STRESSBUILDDIR) $(STRESSDIR)/expected 120

# ThreadSanitizer builds: the same sources, instrumented (task.c
# announces its stack switches to TSan as fibers in this build).
$(TSANDIR)/rt/%.o: %.c | $(TSANDIR)/rt
	$(CC) $(RUNTIMECFLAGS) $(TSANFLAGS) -c $< -o $@

$(TSANRTLIB): $(TSANRTOBJS)
	ar rcs $@ $(TSANRTOBJS)

$(TSANDIR)/lib/%.c: libalef/std/%.l $(BOOTSTRAP_ALEFC) | $(TSANDIR)/lib
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $@ $<

$(TSANDIR)/lib/%.o: $(TSANDIR)/lib/%.c
	$(CC) $(SAMPLECFLAGS) $(TSANFLAGS) -c $< -o $@

$(TSANSTDLIB): $(TSANSTDOBJS)
	ar rcs $@ $(TSANSTDOBJS)

$(TSANDIR)/stress/%.c: $(STRESSDIR)/%.l $(BOOTSTRAP_ALEFC) | $(TSANDIR)/stress
	ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $@ $<

$(TSANDIR)/stress/%: $(TSANDIR)/stress/%.c $(TSANRTLIB) $(TSANSTDLIB)
	$(CC) $(SAMPLECFLAGS) $(TSANFLAGS) $< $(TSANSTDLIB) $(TSANRTLIB) -o $@

test-tsan: $(TSANSTRESSBINS) $(TOOLSBUILD)/run_stress_tests
	@TSAN_OPTIONS="$(TSAN_OPTIONS_TEST)" $(TOOLSBUILD)/run_stress_tests $(TSANDIR)/stress $(STRESSDIR)/expected 900

# C programs that need the Alef libc's own headers (tests/libc-c/*.c: e.g.
# <tgmath.h>, which glibc refuses for non-GNU compilers): hosted static
# link against this tree's freshly built libc; each must exit 0.
LIBCCTESTS := $(wildcard $(TESTDIR)/libc-c/*.c)
LIBCUNIX   := $(BUILDDIR)/libc/$(LIBCARCH)-unix
test-libc-c: $(BOOTSTRAP_ALEFC) $(HOSTEDRT)
	@$(MAKE) --no-print-directory build-alef-libc LIBCPLATFORM=unix >/dev/null
	@w=$$(mktemp -d /tmp/alef-libcc.XXXXXX); st=0; n=0; \
	for t in $(LIBCCTESTS); do \
		b=$$(basename $$t .c); n=$$((n+1)); \
		if ALEF_NOSTDINC=1 ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -static -std=gnu11 \
		     -Ilibc/arch/$(LIBCARCH) -Ilibc/arch/generic -I$(LIBCUNIX)/include -Ilibc/include \
		     -e _start -nostdlib -o $$w/$$b $$t $(LIBCUNIX)/crt1.o $(LIBCUNIX)/libc.a \
		     $(LIBCUNIX)/libposix.a >$$w/$$b.log 2>&1 && timeout 60 $$w/$$b >>$$w/$$b.log 2>&1; \
		then echo "ok: libc-c $$b"; else echo "FAIL: libc-c $$b"; cat $$w/$$b.log; st=1; fi; \
	done; \
	echo "$$n libc-c programs checked"; \
	[ $$st = 0 ] && rm -rf $$w; exit $$st

# The Alef standard library (<alef.h>, <bio.h>, <regexp.h>): every
# tests/lib/*.l through THREE routes - native (-6, libalefstd6.a +
# libalefrt.so), static (-6 -static, libalefstd6.a + libalefrt6.a +
# Alef libc), and C99 (alefc -o .c, cc, libalefstd.a + libalefrt.a) -
# each compared byte for byte with tests/lib/expected/<name>.out.
STDLIBTESTS := $(wildcard $(TESTDIR)/lib/*.l)
test-stdlib: $(BOOTSTRAP_ALEFC) $(RUNTIMESOLIB) $(RUNTIMELIB) $(RUNTIMELIB6) $(LIBSTD) $(LIBSTD6)
	@w=$$(mktemp -d /tmp/alef-stdlib.XXXXXX); st=0; n=0; \
	for t in $(STDLIBTESTS); do \
		b=$$(basename $$t .l); exp=$(TESTDIR)/lib/expected/$$b.out; n=$$((n+1)); \
		if ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -o $$w/$$b.6 $$t >$$w/$$b.6.log 2>&1 && \
		   timeout 60 $$w/$$b.6 >$$w/$$b.6.out 2>&1 && cmp -s $$w/$$b.6.out $$exp; \
		then echo "ok: stdlib $$b (native)"; else echo "FAIL: stdlib $$b (native)"; st=1; fi; \
		if ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -static -o $$w/$$b.s $$t >$$w/$$b.s.log 2>&1 && \
		   timeout 60 $$w/$$b.s >$$w/$$b.s.out 2>&1 && cmp -s $$w/$$b.s.out $$exp; \
		then echo "ok: stdlib $$b (static)"; else echo "FAIL: stdlib $$b (static)"; cat $$w/$$b.s.log; st=1; fi; \
		if ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $$w/$$b.c $$t >$$w/$$b.c.log 2>&1 && \
		   $(CC) $(SAMPLECFLAGS) -Werror $$w/$$b.c $(LIBSTD) $(RUNTIMELIB) -o $$w/$$b.c99 >>$$w/$$b.c.log 2>&1 && \
		   timeout 60 $$w/$$b.c99 >$$w/$$b.c99.out 2>&1 && cmp -s $$w/$$b.c99.out $$exp; \
		then echo "ok: stdlib $$b (c99)"; else echo "FAIL: stdlib $$b (c99)"; st=1; fi; \
	done; \
	echo "$$n stdlib programs checked (3 routes each)"; \
	[ $$st = 0 ] && rm -rf $$w; exit $$st

test-native-samples: $(BOOTSTRAP_ALEFC) $(RUNTIMESOLIB) $(LIBSTD6) $(TOOLSBUILD)/run_native_samples
	@$(TOOLSBUILD)/run_native_samples $(BOOTSTRAP_ALEFC) $(SAMPLESDIR)

test-pipeline-parity: $(BOOTSTRAP_ALEFCC) $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld $(RUNTIMESOLIB) $(LIBSTD6) $(TOOLSBUILD)/run_pipeline_parity
	@$(TOOLSBUILD)/run_pipeline_parity $(abspath $(BOOTSTRAP_ALEFCC)) $(abspath $(BUILDDIR)/alef-as) $(abspath $(BUILDDIR)/alef-ld) $(abspath $(RUNTIMESOLIB)) $(abspath $(LIBSTD6)) $(abspath $(INCDIR)/alef) $(abspath $(SAMPLESDIR))

measure-process-overhead: $(BOOTSTRAP_ALEFCC) $(BUILDDIR)/alef-as $(TOOLSBUILD)/measure_process_overhead
	@$(TOOLSBUILD)/measure_process_overhead $(abspath $(BOOTSTRAP_ALEFCC)) $(abspath $(BUILDDIR)/alef-as) $(abspath $(INCDIR)/alef) $(abspath $(SAMPLESDIR))

# The native and C99 suites again, compiled by the self-hosted toolchain:
# alef-cc compiled by its own IR backend is the largest program that
# backend generates, and a miscompile in it shows up only here.
test-selfhost: $(ALEFC) $(HOSTEDRT) $(TOOLSBUILD)/run_native_tests $(TOOLSBUILD)/run_c99_tests
	@$(TOOLSBUILD)/run_native_tests $(abspath $(ALEFC)) $(INCDIR)/alef $(SYSTEM_INCLUDE_ARG)
	@$(TOOLSBUILD)/run_c99_tests $(abspath $(ALEFC))

# docs/en/book/04a-middle-end.md (code quality): .text of the self-hosted alef-cc and the sum
# over tests/native's executables (size(1) only reads the ELF headers).
MEASUREDIR := $(BUILDDIR)/measure
measure-code-size: $(ALEFC) $(BOOTSTRAP_ALEFC) $(HOSTEDRT)
	@rm -rf $(MEASUREDIR) && mkdir -p $(MEASUREDIR)
	@printf 'alef-cc (self-hosted) .text: %s\n' "$$(size $(ALEFCC) | awk 'NR==2{print $$1}')"
	@n=0; t=0; for f in $(TESTDIR)/native/*.l; do \
		b=$(MEASUREDIR)/$$(basename $$f .l); \
		ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -6 -o $$b $$f >/dev/null 2>&1 || \
			{ echo "measure-code-size: $$f does not compile" >&2; exit 1; }; \
		t=$$((t + $$(size $$b | awk 'NR==2{print $$1}'))); n=$$((n + 1)); \
	done; printf 'tests/native (%d programs) .text: %d\n' $$n $$t

# Each tests/bench/*.c compiled by the bootstrap toolchain: the least user
# CPU time of five runs (wall time is too noisy on a shared machine).  A
# program that does not print tests/bench/expected/<name>.out fails.
measure-speed: $(BOOTSTRAP_ALEFC) $(HOSTEDRT)
	@mkdir -p $(MEASUREDIR)
	@st=0; for f in $(TESTDIR)/bench/*.c; do \
		n=$$(basename $$f .c); b=$(MEASUREDIR)/$$n; \
		ALEFINC=$(INCDIR)/alef $(BOOTSTRAP_ALEFC) -o $$b $$f || { st=1; continue; }; \
		t=$$(B=$$b bash -c 'TIMEFORMAT=%U; for k in 1 2 3 4 5; do { time $$B >$$B.out; } 2>&1; done' | \
			sort -n | head -1); \
		if cmp -s $$b.out $(TESTDIR)/bench/expected/$$n.out; then \
			printf '%-8s %s s user\n' $$n "$$t"; \
		else echo "measure-speed: $$n: wrong result" >&2; st=1; fi; \
	done; exit $$st

coverage: test
	gcov -b -o $(BUILDDIR) $(SRCS)
	mv -f *.gcov $(BUILDDIR)/

clean:
	rm -rf $(BUILDDIR)

# ---------------------------------------------------------------------------
# Self-host: recompile the compiler through alefc-bootstrap / alef-ld,
# writing final build/alefc and build/alef-cc. Folded into `all` so a
# plain `make` produces the installable toolchain.
# ---------------------------------------------------------------------------
SELFDIR := $(BUILDDIR)/selfhost

# Hermetic libc headers for self-host when SYSTEM_INCLUDE is unset
# (glibc headers use GNU constructs alefc does not implement).
ifeq ($(SYSTEM_INCLUDE),)
LIBCARCH ?= x86_64
LIBCBUILD := $(BUILDDIR)/libc/$(LIBCARCH)
SELFHOST_SYSFLAGS := -Ilibc/arch/$(LIBCARCH) -Ilibc/arch/generic \
	-I$(LIBCBUILD)/include -Ilibc/include
SELFHOST_HEADER_DEPS := $(LIBCBUILD)/include/bits/alltypes.h \
	$(LIBCBUILD)/include/bits/syscall.h $(LIBCBUILD)/src/internal/version.h
else
SELFHOST_SYSFLAGS := -I$(SYSTEM_INCLUDE)
SELFHOST_HEADER_DEPS :=
endif

# ALEFC_SELFHOST: uint is an Alef keyword - see include/compat/u.h.
# -fPIE + alef-ld -pie: the self-hosted toolchain is itself a position-
# independent executable, loaded at a random address like any other.
SELFHOST_CPPFLAGS := -fPIE -DALEFC_SELFHOST -DALEFC_SYSTEM_TYPES \
	-I$(INCDIR) -I$(RUNTIMEINCDIR) -I$(SRCDIR) -I$(FRONTENDDIR) -I$(BUILDDIR) -Iisa -I$(BUILDDIR)/isa \
	$(SELFHOST_SYSFLAGS) $(ALEF_ARCH_DEFS) $(ALEF_FEATURE_DEFS)

SELF_SRCS := $(SRCS)
SELF_OBJS := $(addprefix $(SELFDIR)/,$(notdir $(SELF_SRCS:.c=.o)))
SELF_ARCHOBJS :=
define ALEF_ADD_SELF_ARCH_OBJS
SELF_ARCHOBJS += $$(patsubst $$(ARCHROOT)/$(1)/%.c,$$(SELFDIR)/$(1)-%.o,$$(wildcard $$(ARCHROOT)/$(1)/*.c))
endef
$(foreach a,$(ALEF_RESOLVED_ARCHES),$(eval $(call ALEF_ADD_SELF_ARCH_OBJS,$(a))))
SELF_FMTOBJS := $(SELFDIR)/fmt-obj6.o
ifneq ($(filter ELF,$(ALEF_RESOLVED_CAPABILITIES)),)
SELF_FMTOBJS += $(SELFDIR)/fmt-elf64.o
SELF_FMTOBJS += $(SELFDIR)/fmt-elf32.o
endif
ifneq ($(filter DWARF,$(ALEF_RESOLVED_CAPABILITIES)),)
SELF_FMTOBJS += $(SELFDIR)/fmt-dwarf.o
endif
SELF_ISAOBJS := $(SELFDIR)/isa-target.o \
	$(SELFDIR)/as-parse.o $(SELFDIR)/as-encode.o $(SELFDIR)/as-asmlib.o \
	$(SELFDIR)/isa-roles.o
SELF_TARGETINFOOBJ := $(SELFDIR)/target-info.o
SELF_TARGETDESCOBJ := $(SELFDIR)/target-desc.o
SELF_MIDDLEOBJS := $(patsubst alef-cc/middle/%.c,$(SELFDIR)/middle-%.o,$(wildcard alef-cc/middle/*.c))
SELF_MAINOBJ := $(SELFDIR)/main.o
SELF_YTABOBJ := $(SELFDIR)/y.tab.o
SELF_STARTOBJ := $(SELFDIR)/runtime-main.o
SELF_DRIVEROBJ := $(SELFDIR)/alefc-driver.o

$(SELFHOST_HEADER_DEPS):
	$(MAKE) -C libc ARCH=$(LIBCARCH) BUILD_DIR=$(abspath $(LIBCBUILD)) $(abspath $@)

$(SELF_OBJS) $(SELF_ARCHOBJS) $(SELF_FMTOBJS) \
	$(SELF_ISAOBJS) $(SELF_TARGETINFOOBJ) $(SELF_TARGETDESCOBJ) $(SELF_MIDDLEOBJS) $(SELF_MAINOBJ) $(SELF_YTABOBJ) $(SELF_STARTOBJ) $(SELF_DRIVEROBJ): | $(SELFHOST_HEADER_DEPS)

$(SELFDIR):
	mkdir -p $@

$(SELFDIR)/%.o: $(SRCDIR)/%.c $(BUILDDIR)/y.tab.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELFDIR)/%.o: $(FRONTENDDIR)/%.c $(BUILDDIR)/y.tab.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELFDIR)/backend.o: $(BACKENDDIR)/backend.c $(BACKENDDIR)/backend.h $(CONFIGSTAMP) $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

define ALEF_SELF_ARCH_OBJ_RULE
$$(SELFDIR)/$(1)-%.o: $$(ARCHROOT)/$(1)/%.c $$(wildcard $$(ARCHROOT)/$(1)/*.h) $$(BACKENDDIR)/backend.h $$(wildcard alef-cc/middle/*.h) $$(BOOTSTRAP_ALEFC) | $$(SELFDIR)
	ALEFINC=$$(INCDIR) ALEF_NOSTDINC=$$(if $$(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$$(SYSTEM_INCLUDE) \
		$$(BOOTSTRAP_ALEFC) -6 $$(SELFHOST_CPPFLAGS) -o $$@ $$<
endef
$(foreach a,$(ALEF_RESOLVED_ARCHES),$(eval $(call ALEF_SELF_ARCH_OBJ_RULE,$(a))))

$(SELFDIR)/fmt-%.o: $(FMTDIR)/%.c $(BUILDDIR)/y.tab.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELFDIR)/isa-target.o: isa/isa_target.c $(BUILDDIR)/isa/architectures.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELF_TARGETINFOOBJ): target/target_info.c target/target_info.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELFDIR)/middle-%.o: alef-cc/middle/%.c $(wildcard alef-cc/middle/*.h) $(BUILDDIR)/y.tab.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELF_TARGETDESCOBJ): target/target.c target/target.h target/target_info.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELFDIR)/as-%.o: alef-as/%.c $(BUILDDIR)/isa/architectures.h $(wildcard alef-as/*.h) $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELFDIR)/isa-roles.o: isa/roles.c isa/roles.h isa/tab_runtime.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELFDIR)/y.tab.o: $(BUILDDIR)/y.tab.c $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELF_STARTOBJ): $(RUNTIMECOMMON)/fmt/main.c $(BUILDDIR)/y.tab.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -o $@ $<

$(SELF_DRIVEROBJ): alefc/main.c $(BUILDDIR)/isa/cpus.h $(BOOTSTRAP_ALEFC) | $(SELFDIR)
	ALEFINC=$(INCDIR) ALEF_NOSTDINC=$(if $(SYSTEM_INCLUDE),,1) ALEF_SYSINC=$(SYSTEM_INCLUDE) \
		$(BOOTSTRAP_ALEFC) -6 $(SELFHOST_CPPFLAGS) -DALEF_INCLUDEDIR='"$(abspath $(INCDIR)/alef)"' -o $@ $<

$(ALEFCC): $(SELF_STARTOBJ) $(SELF_MAINOBJ) $(SELF_YTABOBJ) $(SELF_OBJS) $(SELF_TARGETINFOOBJ) $(SELF_TARGETDESCOBJ) $(SELF_MIDDLEOBJS) \
		$(SELF_ARCHOBJS) $(SELF_FMTOBJS) \
		$(SELF_ISAOBJS) $(RUNTIMESOLIB) $(BUILDDIR)/alef-ld
	$(BUILDDIR)/alef-ld -d -pie -extralib $(RUNTIMESOLIB) -runpath '$$ORIGIN' -o $@ \
		$(SELF_STARTOBJ) $(SELF_MAINOBJ) $(SELF_YTABOBJ) $(SELF_OBJS) $(SELF_TARGETINFOOBJ) $(SELF_TARGETDESCOBJ) $(SELF_MIDDLEOBJS) \
		$(SELF_ARCHOBJS) $(SELF_FMTOBJS) $(SELF_ISAOBJS)

$(ALEFC): $(SELF_DRIVEROBJ) $(SELF_TARGETDESCOBJ) $(SELF_TARGETINFOOBJ) $(ALEFCC) $(BUILDDIR)/alef-ld
	$(BUILDDIR)/alef-ld -d -pie -o $@ $(SELF_DRIVEROBJ) $(SELF_TARGETDESCOBJ) $(SELF_TARGETINFOOBJ)

# ---------------------------------------------------------------------------
# Table-driven alef-as pipeline. Fully
# independent of everything above: it does not build, link against, or
# get pulled in by `all`/`test`/`clean`'s existing dependencies - `make
# alef-as` is its own, separately-invoked entry point. tab2c compiles
# every isa/tables/*.tab file into a static C table under
# $(BUILDDIR)/isa/; adding a new architecture is "drop a new
# isa/tables/<name>.tab file, run `make alef-as`" - nothing in this
# section needs editing to do that, by design. isa/tables/ mirrors
# tasm/tables/'s own layout; isa/ itself holds the
# shared runtime types (tab_runtime.h) and generation script, common
# to every architecture, with tables/ holding just the per-arch data.
# ---------------------------------------------------------------------------
TAB2C        := $(BUILDDIR)/tools/tab2c
ISATABDIR    := isa/tables
ISATABS      := $(addprefix $(ISATABDIR)/,$(addsuffix .tab,$(ALEF_RESOLVED_TABS)))
ISABUILDDIR  := $(BUILDDIR)/isa
ISAHEADERS   := $(patsubst $(ISATABDIR)/%.tab,$(ISABUILDDIR)/%.tab.h,$(ISATABS))
# A processor's table includes its ancestors' (.INCLUDE: ez80.tab ->
# z180.tab -> z80.tab -> 8080.tab), so each generated header depends on
# every table.
ISAINCTABS   := $(wildcard $(ISATABDIR)/*.tab)

ALEFASSRCDIR := alef-as
ALEFASSRCS   := $(wildcard $(ALEFASSRCDIR)/*.c)
ALEFASOBJDIR := $(BUILDDIR)/alef-as-obj
ALEFASOBJS   := $(addprefix $(ALEFASOBJDIR)/,$(notdir $(ALEFASSRCS:.c=.o)))
# objfmt/obj6.c: the relocatable-object writer, genuinely shared (native.c's
# -6 backend and alef-ld/link.c both already link against it) - alef-as
# links against it too, instead of objfmt/elf64.c (dropped entirely this
# session: alef-as writes an OBJECT, never an ELF executable directly
# - see main.c's own note on why that earlier design was real layering
# debt). Not asm6.c/native.c/six.h - those stay compiler-owned, tied to
# native.c's own Inst/Adres IR, nothing alef-as's own table-driven
# encoder shares with them.
ALEFASOBJS   += $(ALEFASOBJDIR)/obj6.o
# isa/roles.c: what the operand roles of the ISA tables mean
ALEFASOBJS   += $(ALEFASOBJDIR)/roles.o
ALEFASCFLAGS := -std=c99 -pedantic -Wall -Wextra -I$(ISABUILDDIR) -Iisa -MMD -MP

.PHONY: isa-tables alef-as clean-alef-as test-asm test-tab2c

# isa/roles.c: tab2c checks the operands of each record as alef-as reads them
$(TAB2C): tools/tab2c/tab2c.c isa/roles.c isa/roles.h isa/tab_runtime.h
	@mkdir -p $(dir $@)
	$(CC) -std=c99 -pedantic -Wall -Wextra -O2 -Iisa -o $@ tools/tab2c/tab2c.c isa/roles.c

$(ISABUILDDIR)/%.tab.h: $(ISATABDIR)/%.tab $(TAB2C) isa/tab_runtime.h $(ISAINCTABS)
	@mkdir -p $(ISABUILDDIR)
	$(TAB2C) $< -o $@ -p $* -r tab_runtime.h

$(ISABUILDDIR)/architectures.h: $(ISAHEADERS) $(GEN_ARCHITECTURES)
	@mkdir -p $(ISABUILDDIR)
	$(GEN_ARCHITECTURES) $(ISATABS) > $@

# The processor lists alone (.CPU), for the driver: it reports and
# forwards -mcpu= without carrying the instruction tables.
ISACPUHEADERS := $(patsubst $(ISATABDIR)/%.tab,$(ISABUILDDIR)/%.cpus.h,$(ISATABS))

$(ISABUILDDIR)/%.cpus.h: $(ISATABDIR)/%.tab $(TAB2C) isa/tab_runtime.h $(ISAINCTABS)
	@mkdir -p $(ISABUILDDIR)
	$(TAB2C) $< -o $@ -p $* -r tab_runtime.h --cpus

$(ISABUILDDIR)/cpus.h: $(ISACPUHEADERS) $(GEN_ARCHITECTURES)
	@mkdir -p $(ISABUILDDIR)
	$(GEN_ARCHITECTURES) --cpus $(ISATABS) > $@

isa-tables: $(ISAHEADERS) $(ISABUILDDIR)/architectures.h

# target.c only ever includes tab_runtime.h/target.h (hand-written,
# -Iisa) and architectures.h (generated, -I$(ISABUILDDIR)) - not the
# rest of $(CFLAGS)'s own front-end include path (parl.h/globl.h),
# same "standalone, no project-specific dependency" reasoning its own
# header comment already gives.
$(BUILDDIR)/isa-target.o: isa/isa_target.c isa/isa_target.h isa/tab_runtime.h $(ISABUILDDIR)/architectures.h | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) $(CPPFLAGS) -Iisa -I$(ISABUILDDIR) -c isa/isa_target.c -o $@

$(ALEFASOBJDIR)/%.o: $(ALEFASSRCDIR)/%.c $(wildcard $(ALEFASSRCDIR)/*.h) objfmt/obj6.h objfmt/reloc.h isa/tab_runtime.h $(ISABUILDDIR)/architectures.h
	@mkdir -p $(ALEFASOBJDIR)
	$(CC) $(ALEFASCFLAGS) -c -o $@ $<

$(ALEFASOBJDIR)/obj6.o: objfmt/obj6.c objfmt/obj6.h objfmt/reloc.h
	@mkdir -p $(ALEFASOBJDIR)
	$(CC) $(ALEFASCFLAGS) -c -o $@ $<

$(ALEFASOBJDIR)/roles.o: isa/roles.c isa/roles.h isa/tab_runtime.h
	@mkdir -p $(ALEFASOBJDIR)
	$(CC) $(ALEFASCFLAGS) -c -o $@ $<

alef-as: $(BUILDDIR)/alef-as

$(BUILDDIR)/alef-as: $(ALEFASOBJS)
	$(CC) $(ALEFASCFLAGS) -o $@ $(ALEFASOBJS)

clean-alef-as:
	rm -rf $(TAB2C) $(ISABUILDDIR) $(ALEFASOBJDIR) $(BUILDDIR)/alef-as

# The bits of the RISC-V immediates, in the table and in the linker's
# riscv_reloc.h (run by `test`, with the other unit tests).
$(BUILDDIR)/test_isa_fields: $(UNITDIR)/test_isa_fields.c isa/roles.c isa/roles.h isa/tab_runtime.h objfmt/riscv_reloc.h $(ISABUILDDIR)/riscv64.tab.h | $(BUILDDIR)
	$(CC) $(CSTD) $(WARN) -Wno-unused-const-variable -Iisa -I$(ISABUILDDIR) $(UNITDIR)/test_isa_fields.c isa/roles.c -o $@

# Tables tab2c must refuse (tests/tab2c/bad) and accept (tests/tab2c/good).
test-tab2c: $(TAB2C) $(TOOLSBUILD)/run_tab2c_tests
	@$(TOOLSBUILD)/run_tab2c_tests $(TAB2C) $(TESTDIR)/tab2c

# Exercises real .s programs
# through alef-as (not alefc -6's own six_encode() path) + alef-ld,
# checked by exit code same as test-native. Separate from `test`
# (alef-as isn't part of the default alefc pipeline) - run explicitly
# via `make test-asm`.
test-asm: $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld $(TOOLSBUILD)/run_asm_tests
	@$(TOOLSBUILD)/run_asm_tests $(BUILDDIR)/alef-as $(BUILDDIR)/alef-ld

# Exercises real RV64I .s
# programs through alef-as -march=riscv64 + alef-ld -march=riscv64,
# run under `qemu-riscv64`, verified and passing (2/2). The test sources/runner
# live OUTSIDE this repo, deliberately: `qemu-riscv64` is an external
# dependency this repo's own `make`/`make test`/`make test-asm` must
# never require (every other test here needs nothing beyond a C
# compiler) - a sibling checkout, alef-arch-tests/riscv/, holds them
# instead (its own component notes/run-tests.sh has the how-to-run story).

# Header dependencies written by -MMD (compiler-generated .d files): a changed
# parl.h/globl.h/obj6.h/... now rebuilds exactly the objects that include it.
-include $(wildcard $(BUILDDIR)/*.d $(BUILDDIR)/alef-as-obj/*.d)
