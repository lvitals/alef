/* Pointer arithmetic over rows of a variable-length array type: `char (*p)[width]`
 * indexed as p[i] (musl lsearch/lfind). */
typedef unsigned long size_t;
static int cmp(const void *a, const void *b){ return *(const int*)a - *(const int*)b; }
static void *lf(const void *key, const void *base, size_t *nelp, size_t width, int (*compar)(const void *, const void *)){
	char (*p)[width] = (void *)base;
	size_t n = *nelp, i;
	for (i = 0; i < n; i++)
		if (compar(key, p[i]) == 0)
			return p[i];
	return 0;
}
int main(void){ int a[4] = {5, 6, 7, 8}; size_t n = 4; int k = 7; int *r = lf(&k, a, &n, sizeof(int), cmp); return r == &a[2] ? 0 : 1; }
