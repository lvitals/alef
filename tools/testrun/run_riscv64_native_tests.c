/* RISC-V native tests under qemu. Replaces tests/run-riscv64-native-tests.sh
 *
 * Usage: run_riscv64_native_tests <alefc> <alefinc> [qemu-riscv64]
 */
#include "util.h"
#include "tr_local.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
read_name(FILE *f, char *name, size_t cap)
{
	char line[512];
	char *p, *start;

	while(fgets(line, sizeof line, f)){
		p = line;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == 0 || *p == '\n' || *p == '#')
			continue;
		start = p;
		while(*p && *p != '\n' && *p != ' ' && *p != '\t')
			p++;
		if((size_t)(p - start) + 1 > cap)
			continue;
		memcpy(name, start, (size_t)(p - start));
		name[p - start] = 0;
		return 1;
	}
	return 0;
}

static int
want_exit(const char *name, int *out)
{
	char path[TR_MaxPath], dir[TR_MaxPath];
	const char *base = strchr(name, '/');

	/* `dir/x`: tests/dir/expected/x.exit */
	if(base != NULL){
		if((size_t)(base - name) >= sizeof dir)
			return 0;
		memcpy(dir, name, (size_t)(base - name));
		dir[base - name] = 0;
		return tr_join3(path, sizeof path, "tests/", dir, "/expected")
		    && tr_join3(path, sizeof path, path, base, ".exit")
		    && tr_isfile(path) && tr_read_exit(path, out);
	}
	if(tr_join3(path, sizeof path, "tests/riscv64-native-expected/", name, ".exit")
	&& tr_isfile(path) && tr_read_exit(path, out))
		return 1;
	return tr_join3(path, sizeof path, "tests/native/expected/", name, ".exit")
	    && tr_isfile(path) && tr_read_exit(path, out);
}

int
main(int argc, char **argv)
{
	const char *alefc, *alefinc, *qemu;
	char work[TR_MaxPath], name[256], src[TR_MaxPath], bin[TR_MaxPath];
	char rtsoft[TR_MaxPath], asmsrc[TR_MaxPath];
	const char *base;
	char *av[12];
	FILE *list;
	int status = 0, ran = 0, rc, ac, want;

	if(argc < 3){
		fprintf(stderr, "usage: %s <alefc> <alefinc> [qemu-riscv64]\n", argv[0]);
		return 2;
	}
	alefc = argv[1];
	alefinc = argv[2];
	qemu = (argc >= 4) ? argv[3] : "qemu-riscv64";

	if(!tr_on_path(qemu)){
		printf("SKIP: qemu-riscv64 not found\n");
		return 0;
	}
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-rv64") != 0)
		return 2;
	tr_setenv("ALEFINC", alefinc);
	tr_copy(rtsoft, sizeof rtsoft, "runtime/bare/riscv64/rtsoft.l");

	list = fopen("tests/riscv64-native.list", "r");
	if(!list){
		tr_rmtree(work);
		return 2;
	}
	while(read_name(list, name, sizeof name)){
		/* `dir/x`: tests/dir/x.l, plus tests/dir/x.s when there is
		 * one (the other side of an ABI test, in assembly) */
		base = strchr(name, '/') != NULL ? strchr(name, '/') + 1 : name;
		asmsrc[0] = 0;
		if(base != name){
			if(!tr_join3(src, sizeof src, "tests/", name, ".l")
			|| !tr_join3(asmsrc, sizeof asmsrc, "tests/", name, ".s")){
				status = 1;
				break;
			}
			if(!tr_isfile(asmsrc))
				asmsrc[0] = 0;
		} else if(!tr_join3(src, sizeof src, "tests/native/", name, ".l")){
			status = 1;
			break;
		}
		if(!tr_join3(bin, sizeof bin, work, "/", base)){
			status = 1;
			break;
		}
		ac = 0;
		av[ac++] = (char *)alefc;
		av[ac++] = "-6";
		av[ac++] = "-march=riscv64";
		av[ac++] = "-static";
		av[ac++] = "-o";
		av[ac++] = bin;
		av[ac++] = rtsoft;
		av[ac++] = src;
		if(asmsrc[0])
			av[ac++] = asmsrc;
		av[ac] = NULL;
		if(tr_run(av, &rc, NULL) != 0 || rc != 0){
			printf("FAIL: compile riscv64 %s\n", name);
			status = 1;
			break;
		}
		av[0] = (char *)qemu;
		av[1] = bin;
		av[2] = NULL;
		tr_run(av, &rc, "/dev/null");
		if(!want_exit(name, &want)){
			printf("FAIL: no expect for %s\n", name);
			status = 1;
			break;
		}
		if(rc != want){
			printf("FAIL: riscv64 %s (exit %d, want %d)\n", name, rc, want);
			status = 1;
			break;
		}
		printf("ok: riscv64 %s\n", name);
		ran++;
	}
	fclose(list);
	tr_rmtree(work);
	printf("%d RISC-V C/Alef tests checked under qemu-riscv64\n", ran);
	return status;
}
