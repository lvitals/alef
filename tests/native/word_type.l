/* `short`/`unsigned short` (2-byte) - locals, a global, a function
 * parameter, arithmetic (both promoted-to-int via IMUL/shifts and
 * kept narrow via storage back into a short), and real unsigned
 * wraparound (mod 65536).
 * Expected: (3000==3000) + (42==42)*2 + (300==300)*4 + (-15==-15)*8 +
 * (4464==4464)*16 = 31. */
extern void exit(int);

short g;

int
add(short a, short b)
{
	return a + b;
}

void main(void)
{
	short a, b, c;
	unsigned short u;
	int r1, r2, r3, r4, r5;

	a = 1000;
	b = 2000;
	c = a + b;
	r1 = (c == 3000);

	g = 42;
	r2 = (g == 42);

	r3 = add(100, 200) == 300;

	a = -5;
	b = 3;
	c = a * b;
	r4 = (c == -15);

	u = 60000;
	u = u + 10000;
	r5 = (u == 4464);

	exit(r1 + r2*2 + r3*4 + r4*8 + r5*16);
}
