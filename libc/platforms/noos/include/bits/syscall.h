/*
 * No operating system. The internal headers name a few system calls in
 * inline code (the futex wait/wake behind locks); they get numbers so
 * that code compiles, and every call fails with ENOSYS.
 */
#define SYS_futex 0
#define SYS_futex_time64 0
