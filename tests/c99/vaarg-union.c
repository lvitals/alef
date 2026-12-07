/* va_arg of a register-sized union, assigned to a union variable (musl semctl). */
#include <stdarg.h>
union U { int i; void *p; };
static long f(int n, ...){ va_list ap; union U a = {0}, b = {0}; va_start(ap, n); a = va_arg(ap, union U); b = va_arg(ap, union U); va_end(ap); return a.i * 100 + b.i; }
int main(void){ union U x, y; x.i = 3; y.i = 4; return f(1, x, y) == 304 ? 0 : 1; }
