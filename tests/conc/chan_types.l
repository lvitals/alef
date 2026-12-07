/* channel element types and non-blocking tests */
#include <alef.h>

chan(byte) cb;
chan(float) cf;
chan(sint) cs;
chan(lint) cl;

void
sender(void)
{
	cb <-= 'x';
	cf <-= 2.5;
	cs <-= -3;
	cl <-= 5000000000;
	terminate(nil);
}

void
main(void)
{
	byte b;
	float f;
	sint s;
	lint l;

	alloc cb, cf, cs, cl;
	proc sender();
	b = <-cb;
	f = <-cf;
	s = <-cs;
	l = <-cl;
	print("%c %d %d %d\n", b, f == 2.5, s, (int)(l/1000000000));
}
