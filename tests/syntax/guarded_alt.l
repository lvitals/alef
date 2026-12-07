/*
 * Grammar coverage (reference manual, section 8): `alt !{ ... }`, a guarded alt (cbody: ! { clist }).
 * Run through both backends; see tests/syntax/README.md.
 */
#include <alef.h>
void
snd(chan(int) a, chan(byte*) b)
{
	a <-= 1;
	b <-= "two";
}
void
main(void)
{
	chan(int) a;
	chan(byte*) b;
	int i, n;
	byte *s;

	alloc a, b;
	proc snd(a, b);
	for(i = 0; i < 2; i++)
		alt !{
		case n = <-a:
			print("int %d\n", n);
			break;
		case s = <-b:
			print("string %s\n", s);
			break;
		}
}
