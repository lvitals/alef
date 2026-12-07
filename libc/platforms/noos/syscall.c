/*
 * No operating system: the cancellable system call behind the internal
 * headers' locks and waits fails like every other one.
 */
#include <errno.h>
#include "syscall.h"

long (__syscall_cp)(syscall_arg_t nr, syscall_arg_t a, syscall_arg_t b,
	syscall_arg_t c, syscall_arg_t d, syscall_arg_t e, syscall_arg_t f)
{
	return -ENOSYS;
}
