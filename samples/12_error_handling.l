/*
 * Alef has three error-handling mechanisms:
 *
 *   check EXPR[, "msg"];   aborts the process (with a source
 *                          location and the optional message) if
 *                          EXPR is zero. Compiled out entirely with
 *                          `alefc -c`.
 *
 *   rescue [NAME] { ... }  declares a block reachable only via
 *                          `raise`/`goto`, never by falling into it -
 *                          the natural place to put cleanup code near
 *                          where a resource was acquired.
 *
 *   raise [NAME];          transfers control to the nearest
 *                          enclosing rescue block, or to one further
 *                          out by name; falling off the end of a
 *                          rescue block resumes normal execution
 *                          after it.
 */
#include <alef.h>
void	*malloc(int);
void	free(void*);
void	memcpy(void*, void*, int);

int
copy(byte *dst, byte *src, int n)
{
	byte *buf;

	check n > 0, "copy: bad length";

	buf = malloc(n);
	rescue {
		free(buf);
		return -1;
	}

	if(src == nil)
		raise;			/* nothing to copy: run the rescue block */

	memcpy(buf, src, n);
	memcpy(dst, buf, n);
	free(buf);
	return 0;
}

void
main(void)
{
	byte dst[16], src[16];

	src[0] = 'x';
	print("copy ok: %d\n", copy(dst, src, 16));
	print("copy nil src: %d\n", copy(dst, nil, 16));
}
