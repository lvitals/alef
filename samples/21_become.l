/*
 * `become expr` works like `return expr` - unless expr is a call to a
 * function returning exactly the current function's type. Then the
 * current function's frame is *replaced* by the callee's, instead of
 * a new frame being pushed: functions that call themselves or each
 * other through become run in constant stack space, however long the
 * chain.
 *
 * Below, the four-state machine from users_guide.md's become section:
 * the states call each other with become, driven by characters that a
 * separate process sends on a channel. count() does ten million
 * iterations through become, which a normal recursive call could
 * not survive.
 */
#include <alef.h>

void stateA(chan(int));
void stateB(chan(int));
void stateC(chan(int));

void
feeder(chan(int) c, byte *input)
{
	while(*input)
		c <-= *input++;
	terminate(nil);
}

void
stateA(chan(int) c)
{
	print("A");
	switch(<-c) {
	default:
	case '1':	become stateA(c);
	case '2':	become stateB(c);
	case '3':	become stateC(c);
	}
}

void
stateB(chan(int) c)
{
	print("B");
	switch(<-c) {
	default:
	case '3':
	case '1':	become stateB(c);
	case '2':	become stateA(c);
	}
}

void
stateC(chan(int) c)
{
	print("C");
	switch(<-c) {
	default:	become stateC(c);
	case '1':	become stateA(c);
	case '2':	become stateB(c);
	case '3':	print("D\n");	/* terminal state */
			break;
	}
}

int
count(int n, int acc)
{
	if(n == 0)
		become acc;		/* not a call: same as return */
	become count(n-1, acc+1);
}

void
main(void)
{
	chan(int) c;

	alloc c;
	proc feeder(c, "1223133");	/* A A B A C A C D */
	stateA(c);

	print("count = %d\n", count(10000000, 0));
}
