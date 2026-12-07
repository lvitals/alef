/*
 * `alt` multiplexes over several channel operations at once - like a
 * `switch` whose cases are send/receive operations instead of
 * constants. When one operand channel is ready, its case runs; when
 * several are ready, one is chosen at random; when none are, the
 * process blocks. Unlike `switch`, there is no `default` case -
 * every case must be a channel operation.
 */
#include <alef.h>

void
kbdproc(chan(int) kbdc)
{
	int i;

	for(i = 0; i < 3; i++)
		kbdc <-= i;
	kbdc <-= -1;			/* -1 signals "done" */
	terminate(nil);
}

void
mouseproc(chan(int) mousec)
{
	int i;

	for(i = 0; i < 3; i++)
		mousec <-= i*100;
	mousec <-= -1;
	terminate(nil);
}

void
main(void)
{
	chan(int) kbd, mouse;
	int r, kbddone, mousedone;

	alloc kbd, mouse;
	proc kbdproc(kbd), mouseproc(mouse);

	kbddone = 0;
	mousedone = 0;
	while(!kbddone || !mousedone) {
		alt {
		case r = <-kbd:
			if(r < 0) {
				kbddone = 1;
				break;
			}
			print("kbd: %d\n", r);
			break;
		case r = <-mouse:
			if(r < 0) {
				mousedone = 1;
				break;
			}
			print("mouse: %d\n", r);
			break;
		}
	}
}
