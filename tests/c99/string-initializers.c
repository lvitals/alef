/*
 * String literals in static initializers.  A string fills a whole array of
 * characters, braced or not, but is one pointer element of an array of
 * pointers - including a one-element list (`{ "reg32", }`, the shape of
 * the ISA tables tab2c generates) and a brace-elided matrix of pointers.
 */
#include <string.h>

static const char *const one[] = { "reg32", };
static const char *m[][2] = { "a", "b", "c", "d" };
static const char *n[2][2] = { { "e", "f" }, { "g", "h" } };
static char braced[] = { "xyz" };
static char rows[][4] = { "ab", "cd" };
static char bare[] = "uvw";
static const char *p = "q";

int
main(void)
{
	if(strcmp(one[0], "reg32") != 0)
		return 1;
	if(strcmp(m[0][0], "a") || strcmp(m[0][1], "b") || strcmp(m[1][0], "c") ||
	   strcmp(m[1][1], "d"))
		return 2;
	if(strcmp(n[1][0], "g") != 0)
		return 3;
	if(sizeof braced != 4 || strcmp(braced, "xyz") != 0)
		return 4;
	if(sizeof rows != 8 || strcmp(rows[1], "cd") != 0)
		return 5;
	if(sizeof bare != 4 || strcmp(bare, "uvw") != 0)
		return 6;
	return strcmp(p, "q") != 0 ? 7 : 0;
}
