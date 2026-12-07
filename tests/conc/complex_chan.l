/* aggregates sent and received by value over channels, also through alt */
#include <alef.h>

aggr P
{
	int	x;
	int	y;
	byte	tag[8];
};

void
sender(chan(P) c, chan(P) d)
{
	P p, q;

	p.x = 3;
	p.y = 4;
	p.tag[0] = 'a';
	c <-= p;
	q.x = 30;
	q.y = 40;
	q.tag[0] = 'b';
	d <-= q;
	terminate(nil);
}

void
main(void)
{
	chan(P) c, d;
	P r, s, t;
	int n;

	alloc c, d;
	proc sender(c, d);
	r = <-c;
	print("plain %d %d %c\n", r.x, r.y, r.tag[0]);
	alt {
	case s = <-d:
		print("alt %d %d %c\n", s.x, s.y, s.tag[0]);
		break;
	}
	t = r;
	t.x = 9;
	n = t.x + r.x;
	print("copy %d\n", n);
}
