/*
 * A resource server (users_guide.md's alarm server): one process owns
 * a resource - here, "alarms" - and clients use it purely through
 * channel operations. A request is a tuple of the delay and a private
 * reply channel: a channel is a type like any other, so the identity
 * of the reply channel travels in the message.
 *
 * With alarms pending the server can't block in a receive, so it
 * polls its input with the always-full asynchronous channel trick:
 * `?alrmch` says a message may be there, and an alt with a case on
 * `dummy` (always ready) never blocks. `break 2` leaves the alt and
 * the enclosing while at once.
 *
 * The server counts time in 1ms ticks rather than reading a clock,
 * so which alarm expires first depends only on the requested delays.
 * It never exits: main ends the program with exits().
 *
 * clicker() is the guide's double-click detector: `ch` is either the
 * pending alarm's reply channel or an always-empty dummy, which turns
 * the alt's second case off without a second alt.
 */
#include <alef.h>

aggr Alarm {
	int	ms;
	chan(int)	ch;
	Alarm	*next;
};

typedef chan(tuple(int, chan(int))) Alarmch;

Alarm*
addalarm(Alarm *l, int ms, chan(int) ch)
{
	Alarm *a;

	alloc a;
	a->ms = ms;
	a->ch = ch;
	a->next = l;
	return a;
}

void
alarmproc(Alarmch alrmch)
{
	int a;
	chan(int)[1] dummy;
	chan(int) reply;
	Alarm *alist, *p, **l;

	alloc dummy;
	dummy <-= 1;		/* fill the channel */
	alist = nil;
	for(;;) {
		if(alist == nil) {
			/* no alarms - block for a client request */
			(a, reply) = <-alrmch;
			alist = addalarm(alist, a, reply);
		} else while(?alrmch) {
			alt {
			case (a, reply) = <-alrmch:
				alist = addalarm(alist, a, reply);
				break 2;
			case <-dummy:
				dummy <-= 1;	/* refill channel */
				break;
			}
		}
		usleep(1000);		/* one 1ms tick */
		for(l = &alist; *l != nil; ) {
			p = *l;
			if(--p->ms <= 0) {
				p->ch <-= 1;	/* alarm expired */
				*l = p->next;
				unalloc p;
			} else
				l = &p->next;
		}
	}
}

void
client(Alarmch alarm, int id, int ms, chan(int) done)
{
	chan(int) ch;

	alloc ch;
	alarm <-= (ms, ch);
	<-ch;
	unalloc ch;
	done <-= id;
}

void
reportclient(int id)
{
	if(id == 1)
		print("client 1: alarm after 9 ticks\n");
	else if(id == 2)
		print("client 2: alarm after 3 ticks\n");
	else
		print("client 3: alarm after 6 ticks\n");
}

void
consumealarm(chan(int) ch)
{
	<-ch;
	unalloc ch;
}

void
clicker(chan(int) clicks, Alarmch alarm, chan(int) done)
{
	int b, lastb;
	chan(int) dummy, ch;

	alloc dummy;
	ch = dummy;
	lastb = 0;
	for(;;) {
		alt {
		case b = <-clicks:
			if(b == 0) {		/* end of input */
				done <-= 1;
				return;
			}
			if(ch == dummy) {
				/* no alarm pending: start one */
				alloc ch;
				alarm <-= (20, ch);
				lastb = b;
			} else {
				task consumealarm(ch);
				ch = dummy;
				if(lastb == b)
					print("double click %d\n", b);
				else
					print("clicks %d %d\n", lastb, b);
			}
			break;
		case <-ch:		/* alarm expired first */
			unalloc ch;
			ch = dummy;
			print("single click %d\n", lastb);
			break;
		}
	}
}

void
main(void)
{
	Alarmch alarm;
	chan(int) done, clicks;
	int i;

	/* The server's coroutine frames are small; keep several of them viable
	 * together on 16-bit machines instead of using the 4 KiB default. */
	if(sizeof(void*) == 2)
		ALEF_stack = 1024;
	alloc alarm, done, clicks;
	proc alarmproc(alarm);

	if(sizeof(void*) == 2)
		ALEF_stack = 512;
	proc client(alarm, 1, 9, done);
	proc client(alarm, 2, 3, done);
	proc client(alarm, 3, 6, done);
	reportclient(<-done);
	reportclient(<-done);
	reportclient(<-done);

	if(sizeof(void*) == 2)
		ALEF_stack = 768;
	proc clicker(clicks, alarm, done);
	clicks <-= 1;		/* two quick clicks of button 1 */
	clicks <-= 1;
	clicks <-= 2;		/* a lone click of button 2 ... */
	/* ... left to time out: 400ms against its 20-tick alarm, in steps
	 * that fit a 16-bit unsigned */
	for(i = 0; i < 20; i++)
		usleep(20000);
	clicks <-= 0;
	<-done;

	exits(nil);
}
