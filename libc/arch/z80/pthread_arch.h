/*
 * One thread and no thread pointer register: the thread pointer is
 * the address of the one thread's descriptor, a static object the
 * platform defines.
 */
extern struct pthread __alef_thread0;

static inline uintptr_t __get_tp()
{
	return (uintptr_t)&__alef_thread0;
}

#define MC_PC __gregs[7]
