/*
 * No operating system: no system calls. The internal headers name
 * them; a call that reaches one fails with ENOSYS.
 */
static inline long __syscall0(long n) { return -ENOSYS; }
static inline long __syscall1(long n, long a) { return -ENOSYS; }
static inline long __syscall2(long n, long a, long b) { return -ENOSYS; }
static inline long __syscall3(long n, long a, long b, long c) { return -ENOSYS; }
static inline long __syscall4(long n, long a, long b, long c, long d) { return -ENOSYS; }
static inline long __syscall5(long n, long a, long b, long c, long d, long e) { return -ENOSYS; }
static inline long __syscall6(long n, long a, long b, long c, long d, long e, long f) { return -ENOSYS; }
