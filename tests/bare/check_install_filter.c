/* Verify slim z80-bare package: no cpm/linux/host dynlib leftovers.
 * Built with $(CC) only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int
path_exists(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0;
}

static int
fail(const char *msg)
{
	fprintf(stderr, "check_install_filter: %s\n", msg);
	return 1;
}

/*
 * argv[1] = DESTDIR+PREFIX root, e.g. build/stage-filter/usr/local
 * Expects lib/alef/targets/z80-bare only; no cpm, libalefrt, or alef/libc.
 */
int
main(int argc, char **argv)
{
	char path[4096];
	const char *root;

	if(argc != 2){
		fprintf(stderr, "usage: %s <prefix-root>\n", argv[0]);
		return 2;
	}
	root = argv[1];

	snprintf(path, sizeof path, "%s/lib/alef/targets/z80-bare/lib/rtsoft-z80.a", root);
	if(!path_exists(path))
		return fail("missing targets/z80-bare/lib/rtsoft-z80.a");

	snprintf(path, sizeof path, "%s/lib/alef/targets/z80-cpm", root);
	if(path_exists(path))
		return fail("z80-cpm sysroot must not be installed");
	snprintf(path, sizeof path, "%s/lib/alef/targets/z80-cpm/lib/libcpm-z80.a", root);
	if(path_exists(path))
		return fail("libcpm must not be installed");

	snprintf(path, sizeof path, "%s/lib/alef/machines/z80-cpm.board", root);
	if(path_exists(path))
		return fail("z80-cpm.board must not be installed");
	snprintf(path, sizeof path, "%s/lib/alef/machines/z80-cpm.mem", root);
	if(path_exists(path))
		return fail("z80-cpm.mem must not be installed");

	snprintf(path, sizeof path, "%s/lib/alef/machines/z80-romram.board", root);
	if(!path_exists(path))
		return fail("missing machines/z80-romram.board");
	snprintf(path, sizeof path, "%s/lib/alef/machines/z80-romram.mem", root);
	if(!path_exists(path))
		return fail("missing machines/z80-romram.mem");

	snprintf(path, sizeof path, "%s/bin/libalefrt.so", root);
	if(path_exists(path))
		return fail("libalefrt.so must not be installed for z80-bare");

	/* alef/libc lands under lib/alef/lib/ (and platform headers). */
	snprintf(path, sizeof path, "%s/lib/alef/lib", root);
	if(path_exists(path))
		return fail("alef/libc sysroot must not be installed for z80-bare");

	snprintf(path, sizeof path, "%s/lib/alef/toolchain.conf", root);
	if(!path_exists(path))
		return fail("missing toolchain.conf");

	return 0;
}
