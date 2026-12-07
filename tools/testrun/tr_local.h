/* Optional tiny helpers shared among testrun tools (include after util.h). */
#ifndef TOOLS_TESTRUN_TR_LOCAL_H
#define TOOLS_TESTRUN_TR_LOCAL_H

#include "util.h"

#include <stdlib.h>
#include <string.h>

static int __attribute__((unused))
tr_on_path(const char *cmd)
{
	const char *path, *p, *start;
	char trial[TR_MaxPath];

	if(strchr(cmd, '/'))
		return tr_isexec(cmd);
	path = getenv("PATH");
	if(!path)
		return 0;
	for(p = path;;){
		start = p;
		while(*p && *p != ':')
			p++;
		if((size_t)(p - start) + strlen(cmd) + 2 > sizeof trial)
			goto next;
		memcpy(trial, start, (size_t)(p - start));
		trial[p - start] = 0;
		if(!tr_join3(trial, sizeof trial, trial, "/", cmd))
			goto next;
		if(tr_isexec(trial))
			return 1;
next:
		if(!*p)
			break;
		p++;
	}
	return 0;
}

static int __attribute__((unused))
tr_file_bytes_equal(const char *a, const char *b)
{
	char ba[65536], bb[65536];
	int na, nb;

	na = tr_readfile(a, ba, sizeof ba);
	nb = tr_readfile(b, bb, sizeof bb);
	if(na < 0 || nb < 0)
		return 0;
	if(na != nb)
		return 0;
	return memcmp(ba, bb, (size_t)na) == 0;
}

typedef struct { char *s; } tr_line;

static int
tr_line_cmp(const void *a, const void *b)
{
	return strcmp(((const tr_line *)a)->s, ((const tr_line *)b)->s);
}

static int __attribute__((unused))
tr_sorted_file_equal(const char *a, const char *b)
{
	char ba[65536], bb[65536];
	tr_line la[512], lb[512];
	int na, nb, i, ca, cb;
	char *p, *save;

	na = tr_readfile(a, ba, sizeof ba);
	nb = tr_readfile(b, bb, sizeof bb);
	if(na < 0 || nb < 0)
		return 0;
	ca = cb = 0;
	for(p = strtok_r(ba, "\n", &save); p && ca < 512; p = strtok_r(NULL, "\n", &save))
		la[ca++].s = p;
	for(p = strtok_r(bb, "\n", &save); p && cb < 512; p = strtok_r(NULL, "\n", &save))
		lb[cb++].s = p;
	if(ca != cb)
		return 0;
	qsort(la, (size_t)ca, sizeof la[0], tr_line_cmp);
	qsort(lb, (size_t)cb, sizeof lb[0], tr_line_cmp);
	for(i = 0; i < ca; i++)
		if(strcmp(la[i].s, lb[i].s) != 0)
			return 0;
	return 1;
}

#endif
