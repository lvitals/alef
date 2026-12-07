/* Informational Obj6 vs assembly+assembler timing.
 * Replaces tests/measure-process-overhead.sh
 *
 * Usage: measure_process_overhead <cc> <as> <inc> <samples> [rounds]
 */
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static unsigned long long
nsec_now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_REALTIME, &ts);
	return (unsigned long long)ts.tv_sec * 1000000000ull + (unsigned long long)ts.tv_nsec;
}

int
main(int argc, char **argv)
{
	const char *cc, *as, *inc, *samples;
	unsigned rounds;
	char work[TR_MaxPath], obj[TR_MaxPath], asmout[TR_MaxPath];
	char src1[TR_MaxPath], src2[TR_MaxPath], iflag[TR_MaxPath];
	char *av[16];
	unsigned long long direct_ns = 0, text_ns = 0;
	unsigned i;
	int ac, rc;

	if(argc < 5){
		fprintf(stderr, "usage: %s <cc> <as> <inc> <samples> [rounds]\n", argv[0]);
		return 2;
	}
	cc = argv[1];
	as = argv[2];
	inc = argv[3];
	samples = argv[4];
	rounds = (argc >= 6) ? (unsigned)atoi(argv[5]) : 7;
	if(rounds == 0)
		rounds = 7;
	if(!tr_join3(src1, sizeof src1, samples, "/07_control.l", "")
	|| !tr_join3(src2, sizeof src2, samples, "/13_buffered_chan.l", "")
	|| !tr_join(iflag, sizeof iflag, "-I", inc))
		return 2;
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-overhead") != 0)
		return 2;

	for(i = 0; i < rounds; i++){
		const char *srcs[2];
		unsigned j;
		unsigned long long t0, t1;

		srcs[0] = src1;
		srcs[1] = src2;
		for(j = 0; j < 2; j++){
			tr_setenv("ALEFINC", inc);
			t0 = nsec_now();
			if(!tr_join3(obj, sizeof obj, work, "/direct.o", "")){
				tr_rmtree(work);
				return 1;
			}
			ac = 0;
			av[ac++] = (char *)cc;
			av[ac++] = "-6";
			av[ac++] = iflag;
			av[ac++] = "-o";
			av[ac++] = obj;
			av[ac++] = (char *)srcs[j];
			av[ac] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0){
				tr_rmtree(work);
				return 1;
			}
			t1 = nsec_now();
			direct_ns += t1 - t0;

			t0 = nsec_now();
			if(!tr_join3(asmout, sizeof asmout, work, "/text.s", "")){
				tr_rmtree(work);
				return 1;
			}
			ac = 0;
			av[ac++] = (char *)cc;
			av[ac++] = "-6";
			av[ac++] = "-S";
			av[ac++] = iflag;
			av[ac++] = "-o";
			av[ac++] = asmout;
			av[ac++] = (char *)srcs[j];
			av[ac] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0){
				tr_rmtree(work);
				return 1;
			}
			if(!tr_join3(obj, sizeof obj, work, "/text.o", "")){
				tr_rmtree(work);
				return 1;
			}
			av[0] = (char *)as;
			av[1] = "-march=x86_64";
			av[2] = "-o";
			av[3] = obj;
			av[4] = asmout;
			av[5] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0){
				tr_rmtree(work);
				return 1;
			}
			t1 = nsec_now();
			text_ns += t1 - t0;
		}
	}

	tr_rmtree(work);
	{
		unsigned runs = rounds * 2;
		double ratio = direct_ns ? (double)text_ns / (double)direct_ns : 0.0;
		printf("process_overhead: %.3fx (assembly+assembler %.3f ms, direct %.3f ms; %u compilations)\n",
		    ratio, (double)text_ns / runs / 1e6, (double)direct_ns / runs / 1e6, runs);
	}
	return 0;
}
