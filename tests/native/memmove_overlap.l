/* memmove over overlapping regions, both directions, plus n == 0 and
 * dst == src: the Z80 family's own memmove (LDIR forward, LDDR
 * backward) and the C one must agree. Exit: the first wrong case. */
extern void exit(int);
void*	memmove(void*, void*, uint);

byte	buf[16];

void
fill(void)
{
	int k;

	for(k = 0; k < 16; k++)
		buf[k] = k;
}

int
same(byte *want, int n)
{
	int k;

	for(k = 0; k < n; k++)
		if(buf[k] != want[k])
			return 0;
	return 1;
}

void
main(void)
{
	byte up[16], down[16];
	int k;

	fill();
	if(memmove(buf + 3, buf, 10) != buf + 3)
		exit(1);
	for(k = 0; k < 16; k++)
		up[k] = k < 3 || k >= 13 ? k : k - 3;
	if(!same(up, 16))
		exit(2);

	fill();
	memmove(buf, buf + 5, 9);
	for(k = 0; k < 16; k++)
		down[k] = k < 9 ? k + 5 : k;
	if(!same(down, 16))
		exit(3);

	fill();
	memmove(buf + 4, buf + 8, 0);
	memmove(buf + 6, buf + 6, 7);
	for(k = 0; k < 16; k++)
		up[k] = k;
	if(!same(up, 16))
		exit(4);
	exit(0);
}
