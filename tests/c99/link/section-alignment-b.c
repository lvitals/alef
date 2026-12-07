#include <stdint.h>

long writable_value = 42;
const long readonly_value = 43;

int check_alignment(void)
{
    return (uintptr_t)&writable_value % sizeof(long) != 0 ||
        (uintptr_t)&readonly_value % sizeof(long) != 0 ||
        writable_value != 42 || readonly_value != 43;
}
