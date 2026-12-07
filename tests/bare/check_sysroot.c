/* Verify staged sysroot: per-target libs, bare ≠ cpm.
 * Built with $(CC) only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
exists(const char *path)
{
	FILE *f;

	f = fopen(path, "rb");
	if(!f)
		return 0;
	fclose(f);
	return 1;
}

static int
fail(const char *msg)
{
	fprintf(stderr, "check_sysroot: %s\n", msg);
	return 1;
}

/*
 * argv[1] = staged root, e.g. build/stage-sysroot/usr/local/lib/alef
 * Expects targets/z80-bare/lib/rtsoft-z80.a (no libcpm) and
 * targets/z80-cpm/lib/{rtsoft-z80.a,libcpm-z80.a}.
 */
int
main(int argc, char **argv)
{
	char path[4096];
	const char *root;

	if(argc != 2){
		fprintf(stderr, "usage: %s <alef-root>\n", argv[0]);
		return 2;
	}
	root = argv[1];

	snprintf(path, sizeof path, "%s/targets/z80-bare/lib/rtsoft-z80.a", root);
	if(!exists(path))
		return fail("missing z80-bare/lib/rtsoft-z80.a");
	snprintf(path, sizeof path, "%s/targets/z80-bare/lib/libcpm-z80.a", root);
	if(exists(path))
		return fail("z80-bare must not contain libcpm-z80.a");

	snprintf(path, sizeof path, "%s/targets/z80-cpm/lib/rtsoft-z80.a", root);
	if(!exists(path))
		return fail("missing z80-cpm/lib/rtsoft-z80.a");
	snprintf(path, sizeof path, "%s/targets/z80-cpm/lib/libcpm-z80.a", root);
	if(!exists(path))
		return fail("missing z80-cpm/lib/libcpm-z80.a");

	/* Shared arch dump must not be the only sysroot anymore. */
	snprintf(path, sizeof path, "%s/lib/z80/libcpm-z80.a", root);
	if(exists(path))
		return fail("legacy lib/z80/libcpm still installed");

	snprintf(path, sizeof path, "%s/machines/z80-romram.board", root);
	if(!exists(path))
		return fail("missing machines/z80-romram.board");
	snprintf(path, sizeof path, "%s/machines/z80-romram.mem", root);
	if(!exists(path))
		return fail("missing machines/z80-romram.mem");

	snprintf(path, sizeof path, "%s/toolchain.conf", root);
	if(!exists(path))
		return fail("missing toolchain.conf");

	return 0;
}
