/*
 * A key-value server, run in-process, as a realistic load on the
 * runtime rather than one feature at a time:
 *
 *  - NSHARD server procs each own a chained hash table of allocated
 *    nodes (alloc/unalloc on every insert and delete) and serve one
 *    request channel, alt'ing with a control channel (statistics,
 *    stop);
 *  - clients - procs, and tasks inside procs - send requests carrying
 *    a private reply channel and check every reply against a local
 *    model of their own keys (each client owns a disjoint key range),
 *    so a lost, duplicated or wrong reply is caught at once;
 *  - the router picks the shard by key, so one client talks to every
 *    shard and every shard to every client.
 *
 * With no argument it runs a fixed number of operations and prints
 * totals that do not depend on scheduling (make test-stress, test-tsan,
 * and the native samples run it that way). `kvserver -t SECONDS` runs
 * for that long instead (make soak): every SECONDS/10 it prints the
 * resident set and the operation rate, and it exits with status 1 if a
 * reply was ever wrong or if memory kept growing after the warm-up.
 */
#include <alef.h>
#include <unistd.h>
#include <fcntl.h>
lint	time(lint*);	/* <time.h> brings prototypes C would clash with */
#include <string.h>

enum {
	NSHARD	= 4,
	NBUCKET	= 257,
	NCPROC	= 4,		/* client procs */
	NCTASK	= 3,		/* client tasks in each of NCTHOST procs */
	NCTHOST	= 2,
	NKEY	= 64,		/* keys per client */
	OPS	= 3000,		/* operations per client, fixed mode */

	Get = 0, Put, Del,
};

aggr Node {
	int	key;
	int	val;
	Node	*next;
};

aggr Req {
	int		op;
	int		key;
	int		val;
	chan(tuple(int, int))	reply;	/* (found, value) */
};

aggr Shard {
	chan(Req)	req;
	chan(int)	ctl;		/* 0: report, 1: stop */
	chan(tuple(int, lint))	stats;	/* (live nodes, served) */
};

Shard	shards[NSHARD];
int	timed;			/* -t: run until `deadline` */
lint	deadline;

void
server(Shard *sh)
{
	Node *tab[NBUCKET], *n, **l;
	Req r;
	int i, c, live, found, val;
	lint served;

	for(i = 0; i < NBUCKET; i++)
		tab[i] = nil;
	live = 0;
	served = 0;
	for(;;) {
		alt {
		case r = <-sh->req:
			found = 0;
			val = 0;
			for(l = &tab[r.key % NBUCKET]; *l != nil; l = &(*l)->next)
				if((*l)->key == r.key)
					break;
			switch(r.op) {
			case Get:
				if(*l != nil) {
					found = 1;
					val = (*l)->val;
				}
				break;
			case Put:
				if(*l == nil) {
					alloc n;
					n->key = r.key;
					n->next = nil;
					*l = n;
					live++;
				}
				(*l)->val = r.val;
				found = 1;
				break;
			case Del:
				if(*l != nil) {
					n = *l;
					*l = n->next;
					unalloc n;
					live--;
					found = 1;
				}
				break;
			}
			served++;
			r.reply <-= (found, val);
			break;
		case c = <-sh->ctl:
			sh->stats <-= (live, served);
			if(c == 1) {
				for(i = 0; i < NBUCKET; i++)
					while(tab[i] != nil) {
						n = tab[i];
						tab[i] = n->next;
						unalloc n;
					}
				return;
			}
			break;
		}
	}
}

/* one request, answered by the key's shard */
tuple(int, int)
call(int op, int key, int val, chan(tuple(int, int)) reply)
{
	Req r;
	int found, v;

	r.op = op;
	r.key = key;
	r.val = val;
	r.reply = reply;
	shards[key % NSHARD].req <-= r;
	(found, v) = <-reply;
	return (found, v);
}

void
client(int id, chan(tuple(int, lint)) done)
{
	chan(tuple(int, int)) reply;
	int model[NKEY], present[NKEY];
	int i, k, op, found, v, bad;
	uint seed;
	lint ops;

	alloc reply;
	for(i = 0; i < NKEY; i++)
		present[i] = 0;
	seed = (uint)(id * 2654435761 + 1);
	bad = 0;
	ops = 0;
	for(;;) {
		if(timed) {
			if((ops & 255) == 0 && time(nil) >= deadline)
				break;
		} else if(ops >= OPS)
			break;
		seed = seed * 1103515245 + 12345;
		k = (int)((seed >> 8) % NKEY);
		op = (int)((seed >> 20) % 10);
		if(op < 5) {			/* get */
			(found, v) = call(Get, id*NKEY + k, 0, reply);
			if(found != present[k] || (found && v != model[k]))
				bad++;
		} else if(op < 9) {		/* put */
			v = (int)(seed & 0xFFFF);
			(found, v) = call(Put, id*NKEY + k, v, reply);
			model[k] = (int)(seed & 0xFFFF);
			present[k] = 1;
		} else {			/* delete */
			(found, v) = call(Del, id*NKEY + k, 0, reply);
			if(found != present[k])
				bad++;
			present[k] = 0;
		}
		ops++;
	}
	/* leave nothing behind: the fixed-mode totals must not depend on
	 * how the clients interleaved */
	for(k = 0; k < NKEY; k++)
		if(present[k])
			call(Del, id*NKEY + k, 0, reply);
	unalloc reply;
	done <-= (bad, ops);
}

void
taskhost(int first, chan(tuple(int, lint)) done)
{
	int i;

	for(i = 0; i < NCTASK; i++)
		task client(first + i, done);
}

/* resident set, in pages */
int
rss(void)
{
	byte buf[128], *p;
	int fd, n;

	fd = open("/proc/self/statm", O_RDONLY);
	if(fd < 0)
		return 0;
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	if(n <= 0)
		return 0;
	buf[n] = 0;
	for(p = buf; *p && *p != ' '; p++)
		;
	return strtoi(p, nil, 10);
}

/* every shard's (live, served), summed */
tuple(int, lint)
report(int stop)
{
	int i, live, l;
	lint served, s;

	live = 0;
	served = 0;
	for(i = 0; i < NSHARD; i++)
		shards[i].ctl <-= stop;
	for(i = 0; i < NSHARD; i++) {
		(l, s) = <-shards[i].stats;
		live += l;
		served += s;
	}
	return (live, served);
}

void
main(int argc, byte **argv)
{
	chan(tuple(int, lint)) done;
	int i, nclient, bad, b, live, secs, warm, now, peak, round;
	lint ops, o, served, t0, last;

	secs = 0;
	t0 = 0;
	if(argc == 3 && strcmp(argv[1], "-t") == 0)
		secs = strtoi(argv[2], nil, 10);
	if(secs > 0) {
		timed = 1;
		t0 = time(nil);
		deadline = t0 + secs;
	}
	for(i = 0; i < NSHARD; i++) {
		alloc shards[i].req, shards[i].ctl, shards[i].stats;
		proc server(&shards[i]);
	}
	alloc done;
	nclient = 0;
	for(i = 0; i < NCPROC; i++)
		proc client(nclient++, done);
	for(i = 0; i < NCTHOST; i++) {
		proc taskhost(nclient, done);
		nclient += NCTASK;
	}

	warm = 0;
	peak = 0;
	if(timed) {
		/* sample while the clients run: after the first tenth, memory
		 * must stay put (the live set is bounded by the key space) */
		round = 0;
		last = t0;
		while(time(nil) < deadline) {
			sleep(1);
			if(time(nil) - last < (secs >= 10 ? secs/10 : 1))
				continue;
			last = time(nil);
			round++;
			now = rss();
			(live, served) = report(0);
			if(round == 1)
				warm = now;
			if(now > peak)
				peak = now;
			print("t+%ds rss %d pages, %d live keys, %ld ops served\n",
				(int)(last - t0), now, live, served);
		}
	}

	bad = 0;
	ops = 0;
	for(i = 0; i < nclient; i++) {
		(b, o) = <-done;
		bad += b;
		ops += o;
	}
	(live, served) = report(1);
	if(!timed) {
		print("clients %d, ops %ld, bad replies %d, live keys %d, served %ld\n",
			nclient, ops, bad, live, served);
		return;
	}
	print("done: %ld ops in %ds, bad replies %d, rss warm %d peak %d pages\n",
		ops, secs, bad, warm, peak);
	/* growth past the warm-up beyond a small margin is a leak */
	if(bad != 0 || (warm > 0 && peak > warm + warm/5 + 256)) {
		print("FAIL\n");
		exits("fail");
	}
	print("ok\n");
}
