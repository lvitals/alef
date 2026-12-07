/* Verify toolchain.conf contents for a staged install.
 * Built with $(CC) only. argv[1]=path to toolchain.conf
 * argv[2]=expected targets= value (exact). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
fail(const char *msg)
{
	fprintf(stderr, "check_toolchain_conf: %s\n", msg);
	return 1;
}

static int
readline(FILE *f, char *buf, size_t cap)
{
	size_t n;

	if(!fgets(buf, (int)cap, f))
		return 0;
	n = strlen(buf);
	while(n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = 0;
	return 1;
}

int
main(int argc, char **argv)
{
	FILE *f;
	char line[512];
	int got_profile = 0, got_targets = 0, got_arch = 0, got_feat = 0;
	const char *path, *want_targets;

	if(argc != 3){
		fprintf(stderr, "usage: %s <toolchain.conf> <targets=value>\n", argv[0]);
		return 2;
	}
	path = argv[1];
	want_targets = argv[2];

	f = fopen(path, "r");
	if(!f)
		return fail("cannot open toolchain.conf");

	while(readline(f, line, sizeof line)){
		if(!strncmp(line, "profile=", 8))
			got_profile = 1;
		else if(!strncmp(line, "targets=", 8)){
			got_targets = 1;
			if(strcmp(line + 8, want_targets) != 0){
				fprintf(stderr, "check_toolchain_conf: targets='%s' want '%s'\n",
					line + 8, want_targets);
				fclose(f);
				return 1;
			}
		}else if(!strncmp(line, "architectures=", 14))
			got_arch = 1;
		else if(!strncmp(line, "features=", 9))
			got_feat = 1;
	}
	fclose(f);

	if(!got_profile)
		return fail("missing profile=");
	if(!got_targets)
		return fail("missing targets=");
	if(!got_arch)
		return fail("missing architectures=");
	if(!got_feat)
		return fail("missing features=");
	return 0;
}
