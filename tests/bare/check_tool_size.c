/* Compare two tool binaries: slim must be strictly smaller than all.
 * Built with $(CC) only. */
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static int
fail(const char *msg)
{
	fprintf(stderr, "check_tool_size: %s\n", msg);
	return 1;
}

int
main(int argc, char **argv)
{
	struct stat sa, ss;
	const char *allpath, *slimpath, *label;

	if(argc != 4){
		fprintf(stderr, "usage: %s <all-binary> <slim-binary> <label>\n", argv[0]);
		return 2;
	}
	allpath = argv[1];
	slimpath = argv[2];
	label = argv[3];

	if(stat(allpath, &sa) != 0)
		return fail("cannot stat all binary");
	if(stat(slimpath, &ss) != 0)
		return fail("cannot stat slim binary");
	if(sa.st_size <= 0 || ss.st_size <= 0)
		return fail("empty binary");
	if(ss.st_size >= sa.st_size){
		fprintf(stderr, "check_tool_size: %s slim=%lld not smaller than all=%lld\n",
			label, (long long)ss.st_size, (long long)sa.st_size);
		return 1;
	}
	printf("ok: %s slim=%lld < all=%lld\n",
		label, (long long)ss.st_size, (long long)sa.st_size);
	return 0;
}
