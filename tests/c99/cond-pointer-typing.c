/* ?: with pointers (C11 6.5.15p6): T* with a null pointer constant
 * (including an unfolded one, `(void*)!(1)`) is T*; T* with a non-null
 * void* is void*. Plus GNU sizeof(void) == 1. This is the machinery
 * tgmath.h's __type1/__type2 rely on. */
#include <stdio.h>
#define TYPE1(c, t) __typeof__(*(0 ? (t*)0 : (void*)!(c)))
#define TYPE2(c, t1, t2) __typeof__(*(0 ? (TYPE1(c, t1)*)0 : (TYPE1(!(c), t2)*)0))
int main(void)
{
	double *dp = 0;
	TYPE2(1, float, double) a;
	TYPE2(0, float, double) b;
	int ok = sizeof(*(0 ? (void*)0 : (double*)0)) == 8 &&
		sizeof(*(0 ? (float*)0 : (void*)!(1))) == 4 &&
		sizeof(*(0 ? (double*)0 : (void*)!(0))) == 1 &&
		sizeof(0 ? dp : (void*)1) == 8 && sizeof a == 4 && sizeof b == 8 &&
		sizeof(void) == 1;
	printf("%s\n", ok ? "ok" : "bad");
	return !ok;
}
