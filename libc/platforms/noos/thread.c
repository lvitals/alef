/*
 * The one thread of a program with no operating system: its
 * descriptor, which the thread pointer names (pthread_arch.h), set up
 * statically since nothing starts the library before main.
 */
#include "pthread_impl.h"

struct pthread __alef_thread0 = {
	.self = &__alef_thread0,
	.detach_state = DT_JOINABLE,
	.locale = &libc.global_locale,
};

/* no host C library under this one (pthread_impl.h) */
int __alef_host_tp;

/* named by __pthread_self() for that host mode only */
pthread_t __alef_host_self(void)
{
	return &__alef_thread0;
}
