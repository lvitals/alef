/*
 * An `if` and a loop whose bodies are longer than a RISC-V conditional
 * branch reaches (4 KiB), and a frame larger than a 12-bit displacement
 * (2 KiB): both came out of the RV64 back end silently wrong.
 */
extern void exit(int);

#define R4(x)	x x x x
#define R16(x)	R4(x) R4(x) R4(x) R4(x)
#define R256(x)	R16(R16(x))

int
longif(int c, int n)
{
	int s;

	s = 0;
	if(c) {
		R256(s = s + n; n = n ^ 1;)
	} else
		s = 7;
	return s;
}

int
longloop(int k)
{
	int s;

	s = 0;
	while(k > 0) {
		R256(s = s + k;)
		k = k - 1;
	}
	return s;
}

int
bigframe(int a, int b)
{
	int v[1000], i, s;

	for(i = 0; i < 1000; i = i + 1)
		v[i] = i + a;
	s = 0;
	for(i = 0; i < 1000; i = i + 1)
		s = s + v[i];
	return s + b;
}

void
main(void)
{
	if(longif(1, 2) != 640)
		exit(1);
	if(longif(0, 2) != 7)
		exit(2);
	if(longloop(3) != 1536)
		exit(3);
	if(bigframe(1, 5) != 500505)
		exit(4);
	exit(42);
}
