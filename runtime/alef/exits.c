/*
 * libalef, portable: exits(msg) ends the whole program, every proc and
 * task with it; a nil or empty message is success.
 */
#include "rt.h"

void
exits(char *msg)
{
	__alef_exit(msg != 0 && *msg != 0);
}
