/* proc/task argument marshalling: integers, pointers, floats, more than six integers */
#include <alef.h>

chan(int) done;

int
fbits(float *p, byte b6, byte b7)
{
	int i;

	for(i = 0; i < 6; i++)
		if(((byte*)p)[i] != 0)
			return 0;
	return ((byte*)p)[6] == b6 && ((byte*)p)[7] == b7;
}

void
sum8(int a, int b, int c, int d, int e, int f, int g, int h, chan(int) c2)
{
	c2 <-= a + 2*b + 3*c + 4*d + 5*e + 6*f + 7*g + 8*h;
	terminate(nil);
}

void
mix(int a, float x, byte b, float y, int *p, chan(int) c2)
{
	c2 <-= a == 1 && fbits(&x, 0xf8, 0x3f) && b == 2 &&
	         fbits(&y, 0xd0, 0x3f) && *p == 100;
	terminate(nil);
}

void
fp10(float a, float b, float c, float d, float e, float f, float g, float h, float i, float j, chan(int) c2)
{
	c2 <-= fbits(&a, 0xf0, 0x3f) && fbits(&b, 0x00, 0x40) &&
	         fbits(&c, 0x08, 0x40) && fbits(&d, 0x10, 0x40) &&
	         fbits(&e, 0x14, 0x40) && fbits(&f, 0x18, 0x40) &&
	         fbits(&g, 0x1c, 0x40) && fbits(&h, 0x20, 0x40) &&
	         fbits(&i, 0x22, 0x40) && fbits(&j, 0x24, 0x40);
	terminate(nil);
}

void
tsk(int n, chan(int) c2)
{
	c2 <-= n*n;
	terminate(nil);
}

void
main(void)
{
	chan(int) c;
	int v, k;

	alloc c;
	k = 100;
	proc sum8(1, 2, 3, 4, 5, 6, 7, 8, c);
	v = <-c;
	print("sum8 %d\n", v);
	proc mix(1, 1.5, 2, 0.25, &k, c);
	v = <-c;
	print("mix %d\n", v);
	proc fp10(1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0, c);
	v = <-c;
	print("fp10 %d\n", v);
	task tsk(7, c);
	v = <-c;
	print("task %d\n", v);
}
