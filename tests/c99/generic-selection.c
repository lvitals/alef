/* C11 _Generic (glibc string.h uses it under _GNU_SOURCE). */
#define kind(x) _Generic((x), int: 1, long: 2, char *: 3, const char *: 3, double: 4, default: 9)
int main(void){ int i = 0; long l = 0; char *p = 0; double d = 0;
	return kind(i) * 1000 + kind(l) * 100 + kind(p) * 10 + kind(d) != 1234 + 0; }
