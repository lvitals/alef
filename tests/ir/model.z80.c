/* z80-cpm: int and pointers are 16 bits, long long 64. */
long long widen(int x, unsigned u)
{
	int *p = &x;

	return (long long)*p + u + sizeof(p);
}
