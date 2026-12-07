/* Direct Obj6 vs textual assembly parity. Replaces tests/run-pipeline-parity.sh
 *
 * Usage: run_pipeline_parity <cc> <as> <ld> <runtime> <libstd> <inc> <samples>
 */
#include "util.h"
#include "tr_local.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t tr_par_alarm;
static void par_alarm(int s){ (void)s; tr_par_alarm = 1; }

static int
run_in_dir(const char *exe, const char *dir, const char *out, const char *err, unsigned to)
{
	pid_t pid;
	int st, fd;
	struct sigaction sa, old;
	char *av[] = { (char *)exe, NULL };

	tr_par_alarm = 0;
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = par_alarm;
	sigaction(SIGALRM, &sa, &old);
	pid = fork();
	if(pid < 0)
		return -1;
	if(pid == 0){
		if(chdir(dir) != 0)
			_exit(127);
		fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if(fd >= 0){
			dup2(fd, 1);
			close(fd);
		}
		fd = open(err, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if(fd >= 0){
			dup2(fd, 2);
			close(fd);
		}
		execv(exe, av);
		_exit(127);
	}
	alarm(to);
	if(waitpid(pid, &st, 0) < 0){
		alarm(0);
		sigaction(SIGALRM, &old, NULL);
		return 124;
	}
	alarm(0);
	sigaction(SIGALRM, &old, NULL);
	if(WIFEXITED(st))
		return WEXITSTATUS(st);
	return 1;
}

static int
mkdir_p(const char *path)
{
	char *av[] = { "mkdir", "-p", (char *)path, NULL };
	int rc;
	return tr_run(av, &rc, NULL) == 0 && rc == 0;
}

static int
build_pair(const char *cc, const char *as, const char *ld, const char *runtime,
    const char *libstd, const char *inc, const char *runtime_dir, const char *dir,
    const char *src)
{
	char direct_o[TR_MaxPath], text_s[TR_MaxPath], text_o[TR_MaxPath];
	char direct[TR_MaxPath], text[TR_MaxPath], iflag[TR_MaxPath];
	char *av[16];
	int ac, rc;

	/* alef-cc wants a single -Idir token (not "-I" + dir). */
	if(!tr_join(iflag, sizeof iflag, "-I", inc)
	|| !tr_join3(direct_o, sizeof direct_o, dir, "/direct.o", "")
	|| !tr_join3(text_s, sizeof text_s, dir, "/text.s", "")
	|| !tr_join3(text_o, sizeof text_o, dir, "/text.o", "")
	|| !tr_join3(direct, sizeof direct, dir, "/direct", "")
	|| !tr_join3(text, sizeof text, dir, "/text", ""))
		return 1;
	tr_setenv("ALEFINC", inc);

	ac = 0;
	av[ac++] = (char *)cc;
	av[ac++] = "-6";
	av[ac++] = iflag;
	av[ac++] = "-o";
	av[ac++] = direct_o;
	av[ac++] = (char *)src;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return 1;

	ac = 0;
	av[ac++] = (char *)cc;
	av[ac++] = "-6";
	av[ac++] = "-S";
	av[ac++] = iflag;
	av[ac++] = "-o";
	av[ac++] = text_s;
	av[ac++] = (char *)src;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return 1;

	av[0] = (char *)as;
	av[1] = "-march=x86_64";
	av[2] = "-o";
	av[3] = text_o;
	av[4] = text_s;
	av[5] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return 1;

	ac = 0;
	av[ac++] = (char *)ld;
	av[ac++] = "-d";
	av[ac++] = "-extralib";
	av[ac++] = (char *)runtime;
	av[ac++] = "-runpath";
	av[ac++] = (char *)runtime_dir;
	av[ac++] = "-o";
	av[ac++] = direct;
	av[ac++] = direct_o;
	av[ac++] = (char *)libstd;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return 1;

	ac = 0;
	av[ac++] = (char *)ld;
	av[ac++] = "-d";
	av[ac++] = "-extralib";
	av[ac++] = (char *)runtime;
	av[ac++] = "-runpath";
	av[ac++] = (char *)runtime_dir;
	av[ac++] = "-o";
	av[ac++] = text;
	av[ac++] = text_o;
	av[ac++] = (char *)libstd;
	av[ac] = NULL;
	if(tr_run(av, &rc, NULL) != 0 || rc != 0)
		return 1;
	return 0;
}

static int
compare_pair(const char *work, const char *name, const char *samples)
{
	char dir[TR_MaxPath], direct[TR_MaxPath], text[TR_MaxPath];
	char drun[TR_MaxPath], trun[TR_MaxPath];
	char dout[TR_MaxPath], derr[TR_MaxPath], tout[TR_MaxPath], terr[TR_MaxPath];
	char unord[TR_MaxPath];
	int drc, trc;

	if(!tr_join3(dir, sizeof dir, work, "/", name)
	|| !tr_join3(direct, sizeof direct, dir, "/direct", "")
	|| !tr_join3(text, sizeof text, dir, "/text", "")
	|| !tr_join3(drun, sizeof drun, dir, "/direct-run", "")
	|| !tr_join3(trun, sizeof trun, dir, "/text-run", "")
	|| !tr_join3(dout, sizeof dout, dir, "/direct.out", "")
	|| !tr_join3(derr, sizeof derr, dir, "/direct.err", "")
	|| !tr_join3(tout, sizeof tout, dir, "/text.out", "")
	|| !tr_join3(terr, sizeof terr, dir, "/text.err", ""))
		return 1;

	drc = run_in_dir(direct, drun, dout, derr, 20);
	trc = run_in_dir(text, trun, tout, terr, 20);
	if(drc != trc){
		fprintf(stderr, "FAIL: pipeline %s: status direct=%d text=%d\n", name, drc, trc);
		return 1;
	}
	if(!tr_join3(unord, sizeof unord, samples, "/expected/", name)
	|| !tr_join(unord, sizeof unord, unord, ".unordered"))
		return 1;
	if(tr_isfile(unord)){
		if(!tr_sorted_file_equal(dout, tout))
			return 1;
	}else if(!tr_file_bytes_equal(dout, tout))
		return 1;
	if(!tr_file_bytes_equal(derr, terr))
		return 1;
	printf("ok: pipeline %s (status/stdout/stderr)\n", name);
	return 0;
}

int
main(int argc, char **argv)
{
	const char *cc, *as, *ld, *runtime, *libstd, *inc, *samples;
	char work[TR_MaxPath], runtime_dir[TR_MaxPath], dir[TR_MaxPath], src[TR_MaxPath];
	char effect_d[TR_MaxPath], effect_t[TR_MaxPath];
	static const char *names[] = {
		"01_hello", "02_types", "03_pointers", "04_aggr", "05_tuple", "06_functions",
		"07_control", "09_alt", "10_task", "11_adt", "12_error_handling",
		"13_buffered_chan", "14_stdlib"
	};
	int n = 0, i;

	if(argc < 8){
		fprintf(stderr,
		    "usage: %s <cc> <as> <ld> <runtime> <libstd> <inc> <samples>\n", argv[0]);
		return 2;
	}
	cc = argv[1];
	as = argv[2];
	ld = argv[3];
	runtime = argv[4];
	libstd = argv[5];
	inc = argv[6];
	samples = argv[7];
	tr_copy(runtime_dir, sizeof runtime_dir, runtime);
	{
		char *slash = strrchr(runtime_dir, '/');
		if(slash)
			*slash = 0;
	}
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-pipeline") != 0)
		return 2;

	for(i = 0; i < (int)(sizeof names / sizeof names[0]); i++){
		char run1[TR_MaxPath], run2[TR_MaxPath];
		if(!tr_join3(dir, sizeof dir, work, "/", names[i])
		|| !tr_join3(run1, sizeof run1, dir, "/direct-run", "")
		|| !tr_join3(run2, sizeof run2, dir, "/text-run", "")
		|| !tr_join3(src, sizeof src, samples, "/", names[i])
		|| !tr_join(src, sizeof src, src, ".l")
		|| !mkdir_p(dir)
		|| !mkdir_p(run1)
		|| !mkdir_p(run2)){
			tr_rmtree(work);
			return 1;
		}
		if(build_pair(cc, as, ld, runtime, libstd, inc, runtime_dir, dir, src) != 0
		|| compare_pair(work, names[i], samples) != 0){
			tr_rmtree(work);
			return 1;
		}
		n++;
	}

	{
		char run1[TR_MaxPath], run2[TR_MaxPath];
		if(!tr_join3(dir, sizeof dir, work, "/effects", "")
		|| !tr_join3(run1, sizeof run1, dir, "/direct-run", "")
		|| !tr_join3(run2, sizeof run2, dir, "/text-run", "")
		|| !mkdir_p(dir)
		|| !mkdir_p(run1)
		|| !mkdir_p(run2)){
			tr_rmtree(work);
			return 1;
		}
	}
	if(!tr_copy(src, sizeof src, "tests/pipeline/effects.l")){
		tr_rmtree(work);
		return 1;
	}
	if(build_pair(cc, as, ld, runtime, libstd, inc, runtime_dir, dir, src) != 0
	|| compare_pair(work, "effects", samples) != 0){
		tr_rmtree(work);
		return 1;
	}
	if(!tr_join3(effect_d, sizeof effect_d, work, "/effects/direct-run/pipeline-effect.txt", "")
	|| !tr_join3(effect_t, sizeof effect_t, work, "/effects/text-run/pipeline-effect.txt", "")){
		tr_rmtree(work);
		return 1;
	}
	if(!tr_file_bytes_equal(effect_d, effect_t)){
		tr_rmtree(work);
		return 1;
	}
	printf("ok: pipeline effects (file contents)\n");
	n++;

	tr_rmtree(work);
	printf("%d pipeline parity programs checked\n", n);
	return 0;
}
