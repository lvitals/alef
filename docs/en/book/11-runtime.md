# Part V — Runtime and libraries

# Chapter 11. The concurrency runtime

Alef's concurrency operations are not compiled to instructions; the compiler translates them into calls to a runtime library, `libalef` (`libalef/rt/posix/alef/`), which is implemented over POSIX. The runtime consists of five source files — `proc.c` (processes), `task.c` (tasks), `chan.c` (channels), `alt.c` (select) and `check.c` (assertions) — and the support layer of Section 11.6.

## 11.1 Processes

A `proc` statement creates a **preemptively scheduled** unit of execution. In `libalef` each `proc` is one POSIX thread (`pthread`), started at the named function with arguments already evaluated by the creator. The processes of a program share one address space. A process is created with a single task, which begins at the function call. The program terminates when all processes have exited.

## 11.2 Tasks: cooperative multiplexing

A `task` is a coroutine within a process. All tasks of a process share memory (including one another's stacks) and are scheduled *non-preemptively*: switching occurs only at communication (`alt`, send, receive) and synchronisation (`QLock.lock`, `Rendez.sleep`) points. The scheduling is real cooperative M:N: each task runs on a private stack and is multiplexed onto the *same operating-system thread* that created it, never onto a thread of its own.

**Context switch.** Tasks are `ucontext`-based coroutines. The register-level primitive for x86-64 (`libalef/rt/posix/amd64/switch_amd64.S`) saves and restores the callee-saved registers `RBX`, `RBP`, `R12–R15` and the stack pointer; it was verified by a fiber harness (fifty-plus runs under GCC and Clang, canaries in every stack, zero corruption). A task terminates when its initial function returns or it calls `terminate`.

**Stacks.** Each task's requested stack size is set by `ALEFstack` (256 KiB by default, with a 16 KiB minimum). The runtime rounds it to a page boundary and maps an inaccessible guard page at each end, so overflow faults at the boundary. The original pthread context remains available as a cleanup context: if it terminates first, the final task switches back to it and its stack is unmapped before `pthread_exit`.

`test_task_runtime` stresses 100 process roots that terminate before their final task, 200 tasks on one scheduler, and an intentional recursive overflow in a subprocess. `test-runtime-sanitize` runs the lifetime cases under AddressSanitizer/LeakSanitizer; `valgrind-runtime` provides the equivalent focused Memcheck entry point where the host's dynamic-loader debug symbols support Valgrind.

## 11.3 Channels

A channel is a runtime object created by `alloc`. Its implementation is a mutex and condition variable per channel.

* **Synchronous** (no buffer): a *rendezvous*. A sender blocks until a receiver takes the value and conversely.
* **Buffered** (`chan(T)[n]`): a circular queue of `n` slots; a send completes immediately while slots are free; a receive blocks only when the queue is empty; a completed receive wakes a blocked sender.
* **Variant protocols** (`chan(T1,T2,…)`): each message carries its type so that an `alt` can demultiplex by type.
* Values are transported by copy; aggregates are transported as byte blobs whose layout signature the compiler computes (`pack.c` mangles names for channel transport so that the two ends agree).

The runtime API used by generated code provides send, receive (`alef_recv()`), the can-send/can-receive tests and the allocation routines that create channels with their buffers. Concurrency defects such as a lost condition-variable wake-up do not show up in functional tests, which run one interleaving; the channel operations are therefore covered by stress tests (`tests/stress/`, `make test-tsan`), which run many.

## 11.4 `alt`

`alt` implements a fair select over communication expressions:

1. the cases are tried in a **random order**;
2. if none can proceed, the thread waits on a *global activity condition variable* which is signalled whenever any channel changes state, and the cases are retried;
3. a case that can proceed without blocking is executed and the `alt` completes.

Because case expressions may be evaluated more than once (once per retry), programs should avoid side effects in them. For variant protocols, each case's l-value type selects the message type; the set of cases must be exhaustive over the union of the channels' types. A channel may participate in at most one `alt` at a time.

## 11.5 Checks, allocation and the language library

* **`check`** compiles to a call of the handler vector `ALEFcheck(location, message)`; the default handler prints both to standard error and exits. The location string, supplied by the compiler, is `file:line: func()`.
* **`alloc`/`unalloc`** call the runtime's allocator, which zero-fills, raises a `check` "no memory" on failure, initialises channels and their buffers for `chan` operands and raises "arena corrupted" on invalid or double release.
* **Polymorphic values** (fat pointers) allocate their storage from the runtime.
* **Locks.** `Lock` (spin lock) and `QLock` (blocking, task-aware) are ADTs of the runtime library.
* **Standard functions** of Alef programs (`print`, `fprint`, `sprint`, `exits`, `terminate`, …) are declared by `<alef.h>` and implemented in the support layer.
* **Alef's own library** (`libalef/std/`: `abs`, `hypot`, `rand`, …) is written in Alef, compiled by the toolchain itself into `libalefstd.a`; it is the seed of a standard library.

## 11.6 The support layer

`libalef/rt/` (headers in `include/compat/`) also contains the C-library surface that the compiler's own source (a port of a Plan 9 program) expects: a formatted-output package with **user-installable verbs** (`fmtinstall`; the compiler uses it to print types and positions), buffered I/O (`Biobuf`), and UTF-8/rune conversion. It is adapted from a stripped-down backport of `lib9`/`libbio` from plan9port (98 files) and compiles natively for amd64. Its role is to let the ported compiler compile under a standard POSIX toolchain with small, documented changes rather than a rewrite.

## 11.7 Scope of native code generation

The concurrency operations are delivered by `libalef` on both routes. The C99 path emits calls into it; the hosted amd64 back-end reaches the same contract through a shared lowering pass, `lowerconc()` (`misc.c`), run on each function body before code generation:

* `<-c` becomes `ALEF_rcv<T>(c, 0)`; for an aggregate element it becomes `ALEF_rcvmem(c, &tmp, size, 0)` followed by `tmp`.
* `proc f(a, b)` / `task f(a, b)` become `ALEF_proc(&thunk, block)`: the arguments are stored in eight-byte slots of a `malloc`ed block, and a per-call-site thunk `void thunk(void *block)` (emitted after the current function) loads them into the System V argument registers and stack slots, calls `f` and frees the block.
* `alt` becomes an `AlefAltCase[]` on the stack, `sel = ALEF_doselect(cases, n)` and a `switch(sel)` over the case bodies, each ending in a `break`.

`rescue`/`raise` are jumps to labels, `break N`/`continue N` index the stack of enclosing compounds (loops, `switch`, `alt`), and `become f(args)` emits `leave; jmp f` after loading the argument registers (constant stack space, as the manual requires). The Z80-family and RISC-V back-ends lower the same statements onto the portable coroutine runtime (`runtime/alef/`); only a target with no concurrency runtime at all (`amd64-bare`) refuses them, with an error at the line of the first construct it cannot run. The sample programs `08`–`13` and the programs of `tests/conc/` run through the native route and are compared with the expected output, repeated to catch scheduling-dependent failures. Open items are stated in Chapter 15.
