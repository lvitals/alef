/* alt with send and receive cases, receive into a variable, and a loop */
#include <alef.h>

void
producer(chan(int) out, int n)
{
	int i;

	for(i = 0; i < n; i++)
		out <-= i;
	out <-= -1;
	terminate(nil);
}

void
consumer(chan(int) in, chan(int) res)
{
	int v, sum;

	sum = 0;
	for(;;){
		v = <-in;
		if(v < 0)
			break;
		sum += v;
	}
	res <-= sum;
	terminate(nil);
}

void
main(void)
{
	chan(int) a, b, res;
	int v, got, sent, sum;

	alloc a, b, res;
	proc producer(a, 5);
	proc consumer(b, res);
	got = 0;
	sent = 0;
	sum = 0;
	while(got < 6 || sent < 4){
		alt {
		case v = <-a:
			got++;
			if(v >= 0)
				sum += v;
			break;
		case b <-= sent*10:
			sent++;
			break;
		}
		if(sent == 4){
			b <-= -1;
			sent++;
		}
	}
	v = <-res;
	print("got %d sum %d consumer %d\n", got, sum, v);
}
