/* Assemble libc x86-64 sources. Replaces tests/run-libc-asm-tests.sh
 *
 * Usage: run_libc_asm_tests <alef-as> [libc-root]
 */
#include "util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int
main(int argc, char **argv)
{
	const char *alefas, *root;
	char work[TR_MaxPath], srcroot[TR_MaxPath], src[TR_MaxPath], obj[TR_MaxPath];
	char mod[256], base[256];
	char *av[8];
	DIR *d1, *d2;
	struct dirent *e1, *e2;
	int total = 0, rc;

	if(argc < 2){
		fprintf(stderr, "usage: %s <alef-as> [libc-root]\n", argv[0]);
		return 2;
	}
	alefas = argv[1];
	root = (argc >= 3) ? argv[2] : "libc";
	if(!tr_join3(srcroot, sizeof srcroot, root, "/src", ""))
		return 2;
	if(tr_mkdtemp(work, sizeof work, "/tmp/alef-libc-asm") != 0)
		return 2;

	d1 = opendir(srcroot);
	if(!d1){
		tr_rmtree(work);
		return 2;
	}
	while((e1 = readdir(d1)) != NULL){
		char sub[TR_MaxPath], x86[TR_MaxPath];
		if(e1->d_name[0] == '.')
			continue;
		if(!tr_join3(sub, sizeof sub, srcroot, "/", e1->d_name)
		|| !tr_join3(x86, sizeof x86, sub, "/x86_64", ""))
			continue;
		d2 = opendir(x86);
		if(!d2)
			continue;
		while((e2 = readdir(d2)) != NULL){
			size_t n;
			if(!strstr(e2->d_name, ".s"))
				continue;
			n = strlen(e2->d_name);
			if(n < 2 || strcmp(e2->d_name + n - 2, ".s") != 0)
				continue;
			if(!tr_copy(mod, sizeof mod, e1->d_name)
			|| !tr_copy(base, sizeof base, e2->d_name))
				continue;
			base[n - 2] = 0;
			if(!tr_join3(src, sizeof src, x86, "/", e2->d_name)
			|| !tr_join3(obj, sizeof obj, work, "/", mod)
			|| !tr_join(obj, sizeof obj, obj, "-")
			|| !tr_join(obj, sizeof obj, obj, base)
			|| !tr_join(obj, sizeof obj, obj, ".o"))
				continue;
			av[0] = (char *)alefas;
			av[1] = "-march=x86_64";
			av[2] = "-o";
			av[3] = obj;
			av[4] = src;
			av[5] = NULL;
			if(tr_run(av, &rc, NULL) != 0 || rc != 0){
				closedir(d2);
				closedir(d1);
				tr_rmtree(work);
				return 1;
			}
			total++;
		}
		closedir(d2);
	}
	closedir(d1);
	tr_rmtree(work);
	if(total != 31)
		return 1;
	printf("%d/31 libc x86_64 assembly sources checked\n", total);
	return 0;
}
