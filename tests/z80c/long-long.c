/* expect: 1 */
/* long long keeps 64 bits (in software). */
int
main(void)
{
	long long x = 1;
	unsigned long long y;

	x <<= 40;
	y = (unsigned long long)x * 3 + 7;
	return y == 3298534883335ULL && (y >> 32) == 768;
}
