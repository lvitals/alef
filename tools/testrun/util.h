/* Shared helpers for host test runners under tools/. System cc only. */
#ifndef TOOLS_TESTRUN_UTIL_H
#define TOOLS_TESTRUN_UTIL_H

#include <stddef.h>
#include <sys/types.h>

enum { TR_MaxPath = 4096, TR_MaxCmd = 65536 };

/* Copy a into out; 0 on overflow. */
int tr_copy(char *out, size_t cap, const char *a);

/* Join a+b into out; 0 on overflow. */
int tr_join(char *out, size_t cap, const char *a, const char *b);

/* Join a+b+c. */
int tr_join3(char *out, size_t cap, const char *a, const char *b, const char *c);

/* Read whole small file into buf (NUL-terminated). Returns length or -1. */
int tr_readfile(const char *path, char *buf, size_t cap);

/* Read first integer from a .exit expectation file. */
int tr_read_exit(const char *path, int *out);

/* Create temp directory; writes path into out. Returns 0 on success. */
int tr_mkdtemp(char *out, size_t cap, const char *prefix);

/* Remove directory tree (best-effort). */
void tr_rmtree(const char *path);

/* Run argv[0..] (NULL-terminated). Returns wait status via *status (exit code
 * in low 8 bits if exited normally). Returns 0 if waitpid ok, -1 on spawn fail.
 * If outpath non-NULL, stdout+stderr go there; else inherited. */
int tr_run(char *const argv[], int *status, const char *outpath);

/* Like tr_run but with timeout seconds (alarm). status 124 on timeout. */
int tr_run_timeout(char *const argv[], int *status, const char *outpath, unsigned timeout_sec);

/* Setenv helper that copies. */
int tr_setenv(const char *k, const char *v);

/* True if path exists as a regular file. */
int tr_isfile(const char *path);

/* True if path is executable (X_OK). */
int tr_isexec(const char *path);

/* Contains substring. */
int tr_contains(const char *hay, const char *needle);

#endif
