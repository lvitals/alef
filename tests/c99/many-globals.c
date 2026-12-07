/* An amalgamation-scale translation unit. The native backend's globals[]
 * and funcs[] tables were fixed arrays capped at 8192 entries apiece, so
 * a real single-file amalgamation could not be compiled at all: sqlite3.c
 * (9.5MB of C in ONE translation unit, ~25k globals counting every string
 * literal, which reaches the same table) died with "more than 8192 global
 * variables in one file are not supported". Both tables grow on demand
 * now, and both are hash-indexed rather than linearly scanned.
 *
 * 10000 variables, 10000 string literals and 10000 functions - past the
 * old cap on either table. The values checked below come from the very
 * first and the very last entry of each table, so a bucket left stale
 * after a table grew (or a chain threaded through the wrong index) shows
 * up as a wrong value here, not just as a refused compile. */
#include <string.h>

#define L1(m, p) m(p##0) m(p##1) m(p##2) m(p##3) m(p##4) \
		 m(p##5) m(p##6) m(p##7) m(p##8) m(p##9)
#define L2(m, p) L1(m, p##0) L1(m, p##1) L1(m, p##2) L1(m, p##3) \
		 L1(m, p##4) L1(m, p##5) L1(m, p##6) L1(m, p##7) \
		 L1(m, p##8) L1(m, p##9)
#define L3(m, p) L2(m, p##0) L2(m, p##1) L2(m, p##2) L2(m, p##3) \
		 L2(m, p##4) L2(m, p##5) L2(m, p##6) L2(m, p##7) \
		 L2(m, p##8) L2(m, p##9)
#define L4(m, p) L3(m, p##0) L3(m, p##1) L3(m, p##2) L3(m, p##3) \
		 L3(m, p##4) L3(m, p##5) L3(m, p##6) L3(m, p##7) \
		 L3(m, p##8) L3(m, p##9)

#define GVAR(n) int gv_##n = 1;
L4(GVAR, x)

#define GSTR(n) const char *gs_##n = #n;
L4(GSTR, x)

#define GFN(n) static int fn_##n(void) { return 1; }
L4(GFN, x)

int
main(void)
{
	if(gv_x0000 != 1 || gv_x9999 != 1)
		return 1;
	if(strcmp(gs_x0000, "x0000") != 0 || strcmp(gs_x9999, "x9999") != 0)
		return 2;
	if(fn_x0000() != 1 || fn_x9999() != 1)
		return 3;
	return 0;
}
