#include <stdint.h>
#include <string.h>

/* Several input sections and alignments, rather than one flat .data. */
static char prefix[] = "abc";
static long data __attribute__((aligned(64))) = 19;
static long zero __attribute__((aligned(4096)));
static const long readonly __attribute__((aligned(64))) = 23;
static const char message[] = "foreign ELF";
static const char *pointer = message + 3;
extern int from_alef(int);
extern int from_alef_aligned(uintptr_t, unsigned long);
static int initialized;
static void __attribute__((constructor)) init(void) { initialized = 1; }
static int local(int n) { return n + 2; }
static int (*callback)(int) = local;
int __attribute__((aligned(64))) foreign(int n)
{
    zero = 7;
    /* Cross-compiler call keeps GCC from folding known alignment to true. */
    if (!from_alef_aligned((uintptr_t)&data, 64) ||
        !from_alef_aligned((uintptr_t)&zero, 4096) ||
        !from_alef_aligned((uintptr_t)&readonly, 64) ||
        !from_alef_aligned((uintptr_t)&foreign, 64))
        return -1;
    if (prefix[0] != 'a' || data != 19 || readonly != 23 || zero != 7 ||
        strcmp(pointer, "eign ELF") || !initialized)
        return -2;
    return from_alef(callback(n));
}
